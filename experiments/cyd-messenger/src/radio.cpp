// SPDX-License-Identifier: GPL-3.0-or-later
#include "radio.h"
#include "firmware.h"
#include "lanlink.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <algorithm>
#include <mutex>
#include <set>
#include <vector>

using namespace cyd;
namespace {
constexpr uint8_t kEveryone[6] = {255, 255, 255, 255, 255, 255};
constexpr uint8_t kChannel = 1;
constexpr uint32_t kPhoneBit = 0x80000000;  // node id of the phone or PC linked to a board
constexpr const char* kFirmware = CYD_VERSION "-cyd";
constexpr int kAttempts = 10;
constexpr uint32_t kHelloEvery = 5 * 60 * 1000, kPeerFresh = 12 * 60 * 1000;
constexpr uint32_t kWifiTry = 15 * 1000, kWifiPause = 2 * 60 * 1000;

struct Air { uint8_t size; uint8_t data[kMaxPacket]; };
struct Pending { Message message; int local; uint8_t packet[kMaxPacket]; size_t size = 0; int attempts = 0; uint32_t nextAt = 0; std::set<uint32_t> acked; };
// What is known about a message on the screen. `packet` is Tonalli's number for a message written there.
struct Track { int local; uint32_t counter, packet, at; int boards = 0; bool tonalli = false, linked = false, sent = false, over = false; };
constexpr uint32_t kConfirmWait = 10 * 1000;

Preferences store;
RadioEvents events;
QueueHandle_t airQueue;
std::string code; Key key; bool grouped = false;
uint32_t self = 0, counter = 0;
std::string myName;
bool longMode = false, inSpanish = false;
ReplayGuard guard;
std::map<uint32_t, std::string> names;
std::map<uint32_t, uint32_t> heard;  // sender -> millis
std::deque<Pending> outbox;
std::deque<Track> tracks;
int nextLocal = 1;
uint32_t helloAt = 0;
std::string answerSoFar;
WiFiUDP lan; std::string wifiName, wifiPassword;
// One connection carries Tonalli; another can wait to prove that it has the key, and then replaces it.
struct WifiClient { NetworkClient net; LanChannel channel; SerialFrames frames; std::string in; uint32_t heard = 0, spoke = 0; bool greeted = false; };
WiFiServer linkServer(kLinkPort); WifiClient tonalli, waiting; Key linkKey;
bool lanUp = false, wifiTrying = false; uint32_t wifiAt = 0;  // when to start, or give up, the next try

std::mutex linkLock;  // Bluetooth callbacks run in another task
MeshLink bleLink(0, kFirmware), usbLink(0, kFirmware), wifiLink(0, kFirmware);
NimBLECharacteristic* fromNum = nullptr;
uint32_t frameCount = 0;
bool notifyBle = false;
volatile uint32_t pinToShow = 0; volatile bool pinChanged = false;
SerialFrames usbFrames; uint32_t usbHeard = 0;

void onAir(const esp_now_recv_info_t*, const uint8_t* data, int size) {  // Wi-Fi task: copy and leave
    if (size <= 0 || size > int(kMaxPacket)) return;
    Air a; a.size = uint8_t(size); memcpy(a.data, data, size);
    xQueueSend(airQueue, &a, 0);
}
void transmit(const uint8_t* data, size_t size) {
    esp_now_send(kEveryone, data, size);
    if (lanUp && lan.beginPacket(IPAddress(255, 255, 255, 255), kLanPort)) { lan.write(data, size); lan.endPacket(); }
}
size_t sealFresh(uint8_t* out, const Message& m) {
    uint8_t nonce[kNonce]; esp_fill_random(nonce, sizeof nonce);  // hardware random: the radio is on
    return seal(out, key, m, nonce);
}
void applyRate() {
    // Every board listens to both kinds, so only the sender's setting matters.
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR);
    esp_now_rate_config_t rate = {};
    rate.phymode = longMode ? WIFI_PHY_MODE_LR : WIFI_PHY_MODE_11B;
    rate.rate = longMode ? WIFI_PHY_RATE_LORA_250K : WIFI_PHY_RATE_1M_L;
    esp_now_set_peer_rate_config(kEveryone, &rate);
}
std::string nameOf(uint32_t id) {
    auto it = names.find(id); if (it != names.end()) return it->second;
    char s[16]; snprintf(s, sizeof s, "CYD %04X", unsigned(id & 0xFFFF)); return s;
}
void toLinks(const std::function<void(MeshLink&)>& f) {
    std::lock_guard<std::mutex> hold(linkLock);
    f(bleLink); f(usbLink); f(wifiLink); notifyBle = true;
}
void report(const Track& t) {
    Tick tick = t.boards || t.tonalli ? Tick::Delivered : t.packet ? Tick::Here : !t.over ? Tick::Sending : t.linked ? Tick::Unconfirmed : Tick::Failed;
    events.tick(t.local, tick, t.boards, t.tonalli);
    if (t.packet) toLinks([&](MeshLink& l) { l.pushReceipt(self, t.packet, t.boards); });
}
void track(int local, uint32_t packet, bool linked, bool sent) {
    if (tracks.size() >= 12) tracks.pop_front();
    Track t{local, counter, packet, millis()}; t.linked = linked; t.sent = sent;
    tracks.push_back(t); if (packet) report(t);
}
void confirmed(uint32_t number, bool tonalli, int boards) {
    for (auto& t : tracks) if (t.counter == number) { t.tonalli |= tonalli; t.boards = std::max(t.boards, boards); report(t); return; }
}
void radioDone(uint32_t number) { for (auto& t : tracks) if (t.counter == number) t.sent = true; }
void giveUp() {
    for (auto& t : tracks) if (!t.over && !t.packet && !t.tonalli && !t.boards && t.sent && (!t.linked || millis() - t.at > kConfirmWait)) { t.over = true; report(t); }
}
void showNode(uint32_t id) {
    std::string n = nameOf(id);
    toLinks([&](MeshLink& l) { l.addNode(id, n); });
}
bool saveGuard() {
    std::vector<uint32_t> flat; for (auto& e : guard.all()) { flat.push_back(e.first); flat.push_back(e.second); }
    if (flat.empty()) { store.remove("seen"); return true; }
    return store.putBytes("seen", flat.data(), flat.size() * 4) == flat.size() * 4;
}
void loadGuard() {
    std::vector<uint32_t> flat(store.getBytesLength("seen") / 4);
    if (!flat.empty()) store.getBytes("seen", flat.data(), flat.size() * 4);
    for (size_t i = 0; i + 1 < flat.size(); i += 2) guard.set(flat[i], flat[i + 1]);
}
bool queue(uint8_t type, const std::string& text, int local) {
    // The counter is saved before use, so a power cut can skip numbers but never repeat one.
    if (store.putUInt("counter", counter + 1) != 4) return false;
    Pending p; p.message.type = type; p.message.sender = self; p.message.counter = ++counter; p.message.text = text; p.local = local;
    outbox.push_back(std::move(p));
    return true;
}
void hello() {
    helloAt = millis() + kHelloEvery + esp_random() % 20000;
    for (auto& p : outbox) if (p.message.type == kHello) return;
    if (grouped) queue(kHello, myName, 0);
}
SendResult submit(uint8_t type, const std::string& text, uint32_t packet, bool linked) {
    if (!grouped) return SendResult::NoGroup;
    if (outbox.size() >= 8) return SendResult::Full;
    int local = nextLocal++;
    if (!queue(type, text, local)) return SendResult::Storage;
    events.text(local, type == kPhoneText ? "" : "me", text, true);
    track(local, packet, linked, false);
    return SendResult::Ok;
}

void incoming(const Air& air) {
    Message m;
    if (!grouped || !open(m, key, air.data, air.size) || m.sender == self) return;
    if (m.type == kAck) {
        if (m.ackTo != self || outbox.empty()) return;
        Pending& p = outbox.front();
        if (p.message.counter == m.ackCounter && isText(p.message.type) && p.acked.insert(m.sender).second) confirmed(p.message.counter, false, int(p.acked.size()));
        return;
    }
    Seen seen = guard.check(m.sender, m.counter);
    if (seen == Seen::Old || !guard.hasRoom(m.sender)) return;
    if (seen == Seen::New) {
        guard.set(m.sender, m.counter);
        if (!saveGuard()) return;  // no tick: the sender will show it as not delivered
        bool stranger = !heard.count(m.sender);
        heard[m.sender] = millis();
        if (m.type == kHello) {
            char id[12]; snprintf(id, sizeof id, "n%08x", unsigned(m.sender));
            if (nameOf(m.sender) != m.text) { names[m.sender] = m.text; store.putString(id, m.text.c_str()); }
            showNode(m.sender);
            if (stranger) helloAt = millis() + 300 + esp_random() % 1500;  // introduce ourselves
        } else {
            bool phone = m.type == kPhoneText;
            std::string who = nameOf(m.sender) + (phone ? " (Tonalli)" : "");
            uint32_t node = phone ? m.sender | kPhoneBit : m.sender;
            events.text(0, who, m.text, false);
            toLinks([&](MeshLink& l) { l.addNode(node, who); l.pushText(node, m.counter, m.text); });
        }
    }
    if (isText(m.type)) {
        Message ack; ack.type = kAck; ack.sender = self; ack.ackTo = m.sender; ack.ackCounter = m.counter;
        uint8_t out[kMaxPacket]; size_t n = sealFresh(out, ack);
        delay(esp_random() % 12);  // several boards answer the same message
        if (n) transmit(out, n);
    }
}
int freshPeers() { int n = 0; for (auto& h : heard) n += millis() - h.second < kPeerFresh; return n; }

// One message at a time, repeated until every nearby board has answered. The replay rule depends on this order.
void outgoing() {
    if (outbox.empty()) return;
    Pending& p = outbox.front();
    bool text = isText(p.message.type);
    bool everyone = text && !p.acked.empty() && int(p.acked.size()) >= freshPeers();
    int limit = text ? (p.acked.empty() ? kAttempts : 5) : 3;
    if (!everyone && int32_t(millis() - p.nextAt) < 0) return;
    if (everyone || p.attempts >= limit) {
        radioDone(p.message.counter);
        outbox.pop_front();
        return;
    }
    if (!p.size) p.size = sealFresh(p.packet, p.message);
    if (!p.size) { radioDone(p.message.counter); outbox.pop_front(); return; }
    transmit(p.packet, p.size);
    p.attempts++;
    p.nextAt = millis() + (text ? 250 + 60 * p.attempts : 120) + esp_random() % 120;
}

// ---- Home Wi-Fi: the same sealed packets, broadcast on the local network
void leaveWifi() {
    WiFi.disconnect(); wifiTrying = false;
    esp_wifi_set_channel(kChannel, WIFI_SECOND_CHAN_NONE);  // where boards without Wi-Fi are listening
}
void dropTonalli() {
    tonalli.net.stop(); waiting.net.stop(); linkServer.end();
    std::lock_guard<std::mutex> hold(linkLock); wifiLink.reset();
}
void speak(WifiClient& c, const std::string& plain) {
    uint8_t nonce[kNonce]; esp_fill_random(nonce, sizeof nonce);
    std::string s = c.channel.seal(plain, nonce);
    c.net.write(reinterpret_cast<const uint8_t*>(s.data()), s.size()); c.spoke = millis();
}
// False: this connection is over.
bool listen(WifiClient& c, const std::function<void(const std::string&)>& heard) {
    uint8_t chunk[256]; int n = c.net.available();
    if (n > 0 && (n = c.net.read(chunk, std::min(n, int(sizeof chunk)))) > 0) c.in.append(reinterpret_cast<char*>(chunk), size_t(n));
    else if (!c.net.connected()) return false;
    if (!c.greeted) {
        if (c.in.size() >= kHelloSize) {
            uint8_t mine[kHelloSize]; esp_fill_random(mine, sizeof mine);
            c.channel.begin(linkKey, reinterpret_cast<const uint8_t*>(c.in.data()), mine, true); c.in.erase(0, kHelloSize);
            c.net.write(mine, sizeof mine); c.greeted = true; speak(c, "");
        }
    }
    std::string plain; int got = 0;
    while (c.greeted && (got = c.channel.open(c.in, plain)) == 1) { c.heard = millis(); heard(plain); }
    return got >= 0 && millis() - c.heard < kLinkLost;
}
void tonalliByWifi() {
    if (!lanUp) return;
    if (!waiting.net) {
        NetworkClient n = linkServer.accept();
        if (n) { waiting = WifiClient(); waiting.net = n; waiting.net.setNoDelay(true); waiting.heard = millis() - kLinkLost + 5000; }  // 5 s to prove itself
    }
    if (waiting.net) {
        bool proven = false; std::string first;
        bool alive = listen(waiting, [&](const std::string& p) { proven = true; first += p; });
        if (!alive) waiting.net.stop();
        else if (proven) {
            tonalli.net.stop(); tonalli = waiting; waiting = WifiClient();
            std::lock_guard<std::mutex> hold(linkLock); wifiLink.reset();
            for (char b : first) if (tonalli.frames.feed(uint8_t(b))) wifiLink.receive(reinterpret_cast<const uint8_t*>(tonalli.frames.frame.data()), tonalli.frames.frame.size());
        }
    }
    if (!tonalli.net) { std::lock_guard<std::mutex> hold(linkLock); if (wifiLink.active()) wifiLink.reset(); return; }
    bool alive = listen(tonalli, [](const std::string& p) {
        std::lock_guard<std::mutex> hold(linkLock);
        for (char b : p) if (tonalli.frames.feed(uint8_t(b))) wifiLink.receive(reinterpret_cast<const uint8_t*>(tonalli.frames.frame.data()), tonalli.frames.frame.size());
    });
    std::string out, frame;
    { std::lock_guard<std::mutex> hold(linkLock);
      if (!alive) wifiLink.reset();
      while (out.size() + 520 < kMaxPlain && wifiLink.next(frame)) out += SerialFrames::wrap(frame); }
    if (!alive) tonalli.net.stop();
    else if (!out.empty() || millis() - tonalli.spoke > kLinkBeat) speak(tonalli, out);
}
void homeNetwork() {
    bool up = WiFi.status() == WL_CONNECTED;
    if (up != lanUp) {
        lanUp = up && lan.begin(kLanPort);
        if (lanUp) { linkServer.begin(); linkServer.setNoDelay(true); wifiTrying = false; helloAt = millis() + 500; }
        else { lan.stop(); dropTonalli(); leaveWifi(); wifiAt = millis() + 5000; }
    }
    if (!lanUp && !wifiName.empty() && int32_t(millis() - wifiAt) >= 0) {
        // Joining moves the radio between channels, so tries are short, spaced out and never during a message.
        // After a start it tries more often, also because new firmware must get back on Wi-Fi to be kept.
        if (wifiTrying) { leaveWifi(); wifiAt = millis() + (millis() < kTrial ? 5000 : kWifiPause); }
        else if (outbox.empty()) { WiFi.begin(wifiName.c_str(), wifiPassword.c_str()); wifiTrying = true; wifiAt = millis() + kWifiTry; }
    }
    for (int i = 0, n; lanUp && i < 4 && (n = lan.parsePacket()) > 0; i++) {
        Air a; bool fits = n <= int(kMaxPacket);
        if (fits) { a.size = uint8_t(n); fits = lan.read(a.data, n) == n; }
        lan.clear();
        if (fits && std::string(reinterpret_cast<char*>(a.data), a.size) == findRequest(self | kPhoneBit)) {
            std::string s = findAnswer(self | kPhoneBit);
            if (lan.beginPacket(lan.remoteIP(), lan.remotePort())) { lan.write(reinterpret_cast<const uint8_t*>(s.data()), s.size()); lan.endPacket(); }
        } else if (fits) incoming(a);
    }
}

// ---- Tonalli over Bluetooth
struct ServerEvents : NimBLEServerCallbacks {
    void onConnect(NimBLEServer*, NimBLEConnInfo&) override {}
    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
        std::lock_guard<std::mutex> hold(linkLock);
        bleLink.reset(); pinToShow = 0; pinChanged = true;
        NimBLEDevice::startAdvertising();
    }
    uint32_t onPassKeyDisplay() override { uint32_t pin = 100000 + esp_random() % 900000; pinToShow = pin; pinChanged = true; return pin; }
    void onAuthenticationComplete(NimBLEConnInfo& info) override {
        pinToShow = 0; pinChanged = true;
        if (!info.isEncrypted() || !info.isAuthenticated()) NimBLEDevice::getServer()->disconnect(info.getConnHandle());
    }
} serverEvents;
struct ToRadio : NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
        NimBLEAttValue v = c->getValue();
        std::lock_guard<std::mutex> hold(linkLock);
        bleLink.receive(v.data(), v.size()); notifyBle = true;
    }
} toRadio;
struct FromRadio : NimBLECharacteristicCallbacks {
    void onRead(NimBLECharacteristic* c, NimBLEConnInfo&) override {
        std::lock_guard<std::mutex> hold(linkLock);
        std::string frame; bleLink.next(frame);
        c->setValue(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
    }
} fromRadio;

void beginBluetooth() {
    char label[24]; snprintf(label, sizeof label, "CYD_%04x", unsigned(self & 0xFFFF));
    NimBLEDevice::init(label);
    NimBLEDevice::setMTU(517);
    NimBLEDevice::setSecurityAuth(true, true, true);  // bonded, PIN shown on this screen, secure connections
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
    NimBLEServer* server = NimBLEDevice::createServer();
    server->setCallbacks(&serverEvents, false);
    NimBLEService* service = server->createService("6ba1b218-15a8-461f-9fa8-5dcae273eafd");
    const uint32_t read = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN;
    service->createCharacteristic("f75c76d2-129e-4dad-a1dd-7866124401e7", NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN, 512)->setCallbacks(&toRadio);
    service->createCharacteristic("2c55e69e-4993-11ed-b878-0242ac120002", read, 512)->setCallbacks(&fromRadio);
    fromNum = service->createCharacteristic("ed9da18c-a800-4f66-a670-aa7547e34453", read | NIMBLE_PROPERTY::NOTIFY, 4);
    fromNum->setValue(uint32_t(0));
    server->start();
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(service->getUUID());
    adv->enableScanResponse(true);
    adv->setName(label);
    adv->start();
}
void links() {
    std::vector<std::string> answers; std::string s;
    std::vector<MeshLink::Text> texts; MeshLink::Text text; std::vector<uint32_t> receipts; uint32_t number;
    // At most 128 bytes a turn, so a noisy cable cannot stop the screen.
    for (int i = 0; i < 128 && Serial.available(); i++) if (usbFrames.feed(uint8_t(Serial.read()))) {
        std::lock_guard<std::mutex> hold(linkLock);
        usbHeard = millis();
        usbLink.receive(reinterpret_cast<const uint8_t*>(usbFrames.frame.data()), usbFrames.frame.size());
    }
    bool notify = false;
    {
        std::lock_guard<std::mutex> hold(linkLock);
        if (usbLink.active() && millis() - usbHeard > 11 * 60 * 1000) usbLink.reset();  // two missed heartbeats
        while (outbox.size() + texts.size() < 8 && (bleLink.takeText(text) || usbLink.takeText(text) || wifiLink.takeText(text))) texts.push_back(text);
        while (bleLink.takeReceipt(number) || usbLink.takeReceipt(number) || wifiLink.takeReceipt(number)) receipts.push_back(number);
        while (bleLink.takeAnswer(s) || usbLink.takeAnswer(s) || wifiLink.takeAnswer(s)) answers.push_back(s);
        while (Serial.availableForWrite() > 0 && usbLink.next(s)) { std::string f = SerialFrames::wrap(s); Serial.write(reinterpret_cast<const uint8_t*>(f.data()), f.size()); }
        notify = notifyBle && bleLink.active(); notifyBle = false;
    }
    if (notify && fromNum) { fromNum->setValue(++frameCount); fromNum->notify(); }
    for (auto& a : answers) {
        answerSoFar += a.substr(2);
        if (a[1] == '+' && answerSoFar.size() < 1500) continue;
        std::string whole = oneLine(answerSoFar); answerSoFar.clear();
        if (cleanText(whole)) events.answer(a[0], a[1] != '!', whole);
    }
    for (uint32_t r : receipts) confirmed(r, true, 0);
    for (auto& t : texts) if (!grouped || submit(kPhoneText, t.text, t.packet, false) != SendResult::Ok) {
        events.text(0, "Tonalli", t.text, false);
        toLinks([&](MeshLink& l) { l.pushReceipt(self, t.packet, 0); });
    }
    giveUp();
}
void useGroup(const std::string& c) { code = c; key = keyFromCode(c); grouped = true; }
}  // namespace

namespace radio {
void begin(RadioEvents e) {
    events = std::move(e);
    Serial.setRxBufferSize(1024); Serial.setTxBufferSize(1024); Serial.begin(115200);
    airQueue = xQueueCreate(8, sizeof(Air));
    store.begin("cyd", false);
    WiFi.persistent(false); WiFi.setAutoReconnect(false); WiFi.mode(WIFI_STA);
#if CONFIG_IDF_TARGET_ESP32C5
    WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);  // the other boards have no 5 GHz, and one radio cannot listen to both
#endif
    esp_wifi_set_channel(kChannel, WIFI_SECOND_CHAN_NONE);
    self = store.getUInt("id", 0);
    if (!self) {  // random, so the hardware address is not revealed; a wiped board becomes a new sender
        do self = esp_random() & 0x7FFFFFFF; while (self == 0 || self == 0x7FFFFFFF);
        store.putUInt("id", self); store.putUInt("counter", 0);
    }
    counter = store.getUInt("counter", 0);
    longMode = store.getBool("long", false); inSpanish = store.getBool("es", false);
    wifiName = store.getString("wifi", "").c_str(); wifiPassword = store.getString("wifipass", "").c_str();
    myName = store.getString("name", "").c_str(); if (myName.empty()) myName = nameOf(self);
    loadGuard();
    for (auto& g : guard.all()) { char id[12]; snprintf(id, sizeof id, "n%08x", unsigned(g.first)); if (store.isKey(id)) names[g.first] = store.getString(id, "").c_str(); }
    names[self] = myName;
    std::string saved = parseCode(store.getString("group", "").c_str()); if (!saved.empty()) useGroup(saved);
    esp_now_init();
    esp_now_peer_info_t peer = {}; memcpy(peer.peer_addr, kEveryone, 6); peer.channel = 0;  // the current one: the home router decides it while joined
    peer.ifidx = WIFI_IF_STA;
    esp_now_add_peer(&peer);
    applyRate();
    esp_now_register_recv_cb(onAir);
    if (store.getBytes("linkkey", linkKey.bytes, sizeof linkKey.bytes) != sizeof linkKey.bytes) {
        esp_fill_random(linkKey.bytes, sizeof linkKey.bytes); store.putBytes("linkkey", linkKey.bytes, sizeof linkKey.bytes);
    }
    for (MeshLink* l : {&bleLink, &usbLink, &wifiLink}) l->setSelf(self | kPhoneBit, std::string(reinterpret_cast<char*>(linkKey.bytes), sizeof linkKey.bytes));
    for (auto& n : names) showNode(n.first);
    beginBluetooth();
    helloAt = millis() + 500 + esp_random() % 1500;
}
void loop() {
    Air a; while (xQueueReceive(airQueue, &a, 0) == pdTRUE) incoming(a);
    if (int32_t(millis() - helloAt) >= 0) hello();
    homeNetwork(); tonalliByWifi(); links(); outgoing();
    if (pinChanged) { pinChanged = false; events.pin(pinToShow); }
}
SendResult send(const std::string& text) {
    std::string t = oneLine(text);
    bool linked = radio::linked();
    SendResult r;
    if (!grouped && linked) {  // one board and Tonalli need no group
        if (store.putUInt("counter", counter + 1) != 4) return SendResult::Storage;
        counter++; int local = nextLocal++;
        events.text(local, "me", t, true); track(local, 0, true, true); r = SendResult::Ok;
    } else r = submit(kText, t, 0, linked);
    if (r == SendResult::Ok) toLinks([&](MeshLink& l) { l.pushText(self, counter, t); });
    return r;
}
bool ask(char kind, const std::string& text) {
    std::lock_guard<std::mutex> hold(linkLock);
    answerSoFar.clear();
    for (MeshLink* l : {&wifiLink, &bleLink, &usbLink}) if (l->active()) { l->pushQuestion(self, esp_random() | 1, kind, clip(oneLine(text), kMaxText - 1)); notifyBle = true; return true; }
    return false;
}
std::string hostName() { char s[16]; snprintf(s, sizeof s, "cyd-%04x", unsigned(self & 0xFFFF)); return s; }
bool hasGroup() { return grouped; }
std::string groupCode() { return prettyCode(code); }
bool setGroup(const std::string& typed) {
    std::string c = parseCode(typed);
    if (c.empty() || store.putString("group", c.c_str()) == 0) return false;
    for (auto& t : tracks) t.sent = true;
    outbox.clear(); heard.clear();  // keep the replay counters: this group may be rejoined later
    useGroup(c); hello(); helloAt = millis() + 3000;
    return true;
}
std::string newCode() { uint8_t r[18]; esp_fill_random(r, sizeof r); return makeCode(r); }
std::string name() { return myName; }
void setName(const std::string& typed) {
    std::string n = clip(oneLine(typed), kMaxName); if (n.empty() || !cleanText(n)) return;
    myName = n; store.putString("name", n.c_str()); names[self] = n; showNode(self); hello();
}
bool longRange() { return longMode; }
void setLongRange(bool on) { longMode = on; store.putBool("long", on); applyRate(); }
bool linked() { std::lock_guard<std::mutex> hold(linkLock); return bleLink.active() || usbLink.active() || wifiLink.active(); }
std::vector<std::string> wifiNetworks() {
    if (wifiTrying) { leaveWifi(); wifiAt = millis() + 1000; }  // a scan cannot run while joining
    std::vector<std::string> found;
    int n = WiFi.scanNetworks();  // strongest first
    for (int i = 0; i < n && found.size() < 8; i++) {
        std::string s = WiFi.SSID(i).c_str();
        if (!s.empty() && cleanText(s) && std::find(found.begin(), found.end(), s) == found.end()) found.push_back(s);
    }
    WiFi.scanDelete();
    if (!lanUp) esp_wifi_set_channel(kChannel, WIFI_SECOND_CHAN_NONE);
    return found;
}
void joinWifi(const std::string& network, const std::string& password) {
    wifiName = network; wifiPassword = password;
    store.putString("wifi", network.c_str()); store.putString("wifipass", password.c_str());
    if (lanUp) { lan.stop(); dropTonalli(); lanUp = false; }
    leaveWifi(); wifiAt = millis() + 500;
}
std::string wifiNetwork() { return wifiName; }
WifiState wifiState() { return wifiName.empty() ? WifiState::Off : lanUp ? WifiState::Joined : WifiState::Joining; }
bool spanish() { return inSpanish; }
void setSpanish(bool on) { inSpanish = on; store.putBool("es", on); }
bool loadTouch(uint16_t d[8]) { return store.getBytes("touch2", d, 16) == 16; }
void saveTouch(const uint16_t d[8]) { store.putBytes("touch2", d, 16); }
int nearby() { return freshPeers(); }
}  // namespace radio
