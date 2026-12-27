// SPDX-License-Identifier: GPL-3.0-or-later
#include "web.h"
#include <Arduino.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <deque>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <memory>
#include "firmware.h"
#include "radio.h"
#if __has_include("update_key.h")
#include "update_key.h"
#else
#include "release_key.h"
#endif

// Arduino would accept new firmware as soon as it starts. Here it must first prove that it can be updated again.
extern "C" bool verifyRollbackLater() { return true; }

namespace {
WebServer server(80);
Preferences saved;
std::function<void(uint32_t)> showPin;
std::function<void(int)> showUpdate;
std::unique_ptr<cyd::FirmwareReader> incoming;
int updateCode = 0, shownPercent = -1; bool settled = false;
struct Line { uint32_t id; std::string from, text; bool mine; };
std::deque<Line> lines;  // the newest, up to kMaxKept bytes, in memory only
constexpr size_t kMaxKept = 4000;
uint32_t lastId = 0, pin = 0, pinUntil = 0, pinAt = 0, pinWrong = 0;
bool pinAsked = false;
int pinTries = 0;
String token;  // one login for all browsers, until the board restarts or the page is turned off
bool on = false, running = false;

const char kPage[] PROGMEM = R"html(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>CYD</title><style>
body{font:17px system-ui,sans-serif;background:#f6eddb;color:#182035;margin:0 auto;max-width:40rem;padding:1rem}button,input{font:inherit;padding:.6rem;border:1px solid #424320;border-radius:.5rem;box-sizing:border-box}
button{background:#424320;color:#fff}input{width:100%;margin:.4rem 0}article{background:#fff;border-radius:.6rem;padding:.6rem;margin:.5rem 0;overflow-wrap:anywhere}.mine{background:#dde4c0;margin-left:3rem}small{opacity:.7}</style></head><body>
<h1 id="title">CYD</h1><p id="note" role="status"></p><section id="login"><button id="ask"></button><form id="enter"><label><span id="pinLabel"></span><input id="pin" inputmode="numeric" autocomplete="off" maxlength="6"></label><button id="go"></button></form></section>
<section id="chat" hidden><div id="list" role="log"></div><form id="send"><label><span id="textLabel"></span><input id="text" autocomplete="off" maxlength="200"></label><button id="sendButton"></button></form>
<form id="rename"><label><span id="nameLabel"></span><input id="name" maxlength="16"></label><button id="renameButton"></button></form>
<form id="update"><label><span id="fileLabel"></span><input id="file" type="file" accept=".cydfw"></label><button id="updateButton"></button></form>
<form id="origin"><label><span id="sourceLabel"></span><input id="source" maxlength="200" inputmode="url" placeholder="http://"></label><button id="sourceButton"></button></form><p><small id="version"></small></p></section><script>
const es=/^es/i.test(navigator.language),$=i=>document.getElementById(i),T=(a,b)=>es?b:a;document.documentElement.lang=es?'es':'en';
$('ask').textContent=T('Show a PIN on the board','Mostrar un PIN en la placa');$('pinLabel').textContent=T('PIN shown on the board','PIN que muestra la placa');$('go').textContent=T('Open','Abrir');
$('textLabel').textContent=T('Message','Mensaje');$('sendButton').textContent=T('Send','Enviar');$('nameLabel').textContent=T('Name of this board','Nombre de esta placa');$('renameButton').textContent=T('Save name','Guardar nombre');$('fileLabel').textContent=T('Update file (.cydfw)','Archivo de actualización (.cydfw)');$('updateButton').textContent=T('Update the board','Actualizar la placa');$('sourceLabel').textContent=T('Or get updates from this address (then use Settings on the board)','O buscar actualizaciones en esta dirección (después usa Ajustes en la placa)');$('sourceButton').textContent=T('Save address','Guardar dirección');
let last=0,updating=false,loaded=false,lost=false;const post=(path,body='')=>fetch(path,{method:'POST',headers:{'X-Cyd':'1','Content-Type':'text/plain'},body});const note=t=>$('note').textContent=t;
async function poll(){if(updating)return void setTimeout(poll,2000);try{const r=await fetch('/messages?after='+last);if(r.status===401){$('login').hidden=false;$('chat').hidden=true;return;}const v=await r.json();if($('chat').hidden)note('');$('login').hidden=true;$('chat').hidden=false;$('title').textContent=v.name;$('version').textContent='Firmware '+v.version;if(!loaded){loaded=true;$('source').value=v.source;}if(!$('name').value)$('name').value=v.name;if(last>v.last){last=0;$('list').replaceChildren();}
for(const m of v.messages){last=m.id;const a=document.createElement('article'),s=document.createElement('small'),p=document.createElement('div');if(m.mine)a.className='mine';s.textContent=m.from;p.textContent=m.text;a.append(s,p);$('list').append(a);a.scrollIntoView();}if(lost){lost=false;note('');}}catch{lost=true;note(T('The board does not answer.','La placa no responde.'));}setTimeout(poll,2000);}
$('ask').onclick=async()=>{const r=await post('/pin');note(r.ok?T('Look at the board.','Mira la placa.'):T('Wait and try again. After many wrong tries the wait is longer; turning this page off and on at the board clears it.','Espera e intenta de nuevo. Tras muchos errores la espera es mayor; apagar y encender esta página en la placa la quita.'));};
$('enter').onsubmit=async e=>{e.preventDefault();const r=await post('/login',$('pin').value);$('pin').value='';if(r.ok){last=0;$('list').replaceChildren();poll();}else note(T('That PIN is not right, or it expired.','El PIN no es correcto o ya venció.'));};
$('send').onsubmit=async e=>{e.preventDefault();const r=await post('/send',$('text').value);if(r.ok)$('text').value='';else note(T('Not sent.','No se envió.'));};
$('rename').onsubmit=async e=>{e.preventDefault();const r=await post('/name',$('name').value);note(r.ok?T('Saved.','Guardado.'):T('Not saved.','No se guardó.'));};
$('origin').onsubmit=async e=>{e.preventDefault();const r=await post('/source',$('source').value.trim());note(r.ok?T('Saved.','Guardado.'):T('Not saved. The address must start with http://','No se guardó. La dirección debe empezar con http://'));};
$('update').onsubmit=async e=>{e.preventDefault();const f=$('file').files[0];if(!f||updating)return;updating=true;$('updateButton').disabled=true;note(T('Updating. Keep the board powered on.','Actualizando. No apagues la placa.'));
let text=T('The update stopped. The board keeps its current firmware.','La actualización se detuvo. La placa conserva su firmware actual.');try{const r=await fetch('/update',{method:'POST',headers:{'X-Cyd':'1','Content-Type':'application/octet-stream'},body:f});
if(r.ok)text=T('Done. The board is restarting; log in again in about 30 seconds.','Listo. La placa se reinicia; entra de nuevo en unos 30 segundos.');else if(r.status===409)text=T('That file is older than the firmware on the board.','Ese archivo es más antiguo que el firmware de la placa.');else if(r.status===403)text=T('Refused: that file is not signed with this board\'s key, or it was changed.','Rechazado: el archivo no está firmado con la clave de esta placa o fue modificado.');else if(r.status===400)text=T('That is not an update file for this board.','Ese no es un archivo de actualización para esta placa.');}catch{}
note(text);$('updateButton').disabled=false;setTimeout(()=>{updating=false;},8000);};poll();</script></body></html>)html";

std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (char c : s) { if (c == '"' || c == '\\') out += '\\'; if (uint8_t(c) < 0x20) out += ' '; else out += c; }
    return out + "\"";
}
void reply(int code, const char* body = "", const char* type = "text/plain") {
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("X-Content-Type-Options", "nosniff");
    server.send(code, type, body);
}
// Memory is scarce: large replies go out in small pieces, without another copy.
void begin(const char* type, size_t size) { server.client().setNoDelay(true); server.setContentLength(size); reply(200, "", type); }
bool part(const char* data, size_t size) {
    for (size_t at = 0; at < size; at += 512) { size_t n = std::min<size_t>(512, size - at); if (server.client().write(reinterpret_cast<const uint8_t*>(data) + at, n) != n) return false; }
    return true;
}
std::string json(const Line& l) { return "{\"id\":" + std::to_string(l.id) + ",\"from\":" + quoted(l.from) + ",\"text\":" + quoted(l.text) + ",\"mine\":" + (l.mine ? "true}" : "false}"); }
bool loggedIn() { return token.length() && server.header("Cookie").indexOf("cyd=" + token) >= 0; }
bool allowed() {
    if (loggedIn()) return true;
    reply(401); return false;
}
// Other web sites cannot add this header without the board's permission, which it never gives.
bool ours() { if (server.header("X-Cyd") == "1") return true; reply(403); return false; }
// The new firmware goes to the unused place in the board's storage. Only a complete, correctly signed file is started.
void startUpdate() {
    updateCode = 0; shownPercent = -1;
    incoming.reset(new cyd::FirmwareReader(kUpdateKey, cyd::versionCode(cyd::kVersion)));
    showUpdate(0);
}
void storeUpdate(const uint8_t* bytes, size_t count) {
    bool stored = true;
    auto result = incoming->feed(bytes, count, [&](const uint8_t* data, size_t size) {
        if (!Update.isRunning()) stored = Update.begin(incoming->imageSize());
        stored = stored && Update.write(const_cast<uint8_t*>(data), size) == size;
    });
    using R = cyd::FirmwareReader;
    if (result == R::NotFirmware) updateCode = 400;
    else if (result == R::Older) updateCode = 409;
    else if (result == R::Forged) updateCode = 403;
    else if (!stored) updateCode = 507;
    else if (result == R::Ready) updateCode = Update.end() ? 204 : 400;
    if (updateCode && updateCode != 204) Update.abort();
    int percent = incoming->imageSize() ? int(uint64_t(incoming->done()) * 100 / incoming->imageSize()) : 0;
    if (percent != shownPercent && !updateCode) showUpdate(shownPercent = percent);
}
// Reads the saved address until `take` returns false. HTTP/1.0, so the body arrives without chunk marks.
bool download(const std::function<bool(const uint8_t*, size_t)>& take) {
    NetworkClient net; HTTPClient http;
    http.useHTTP10(true); http.setConnectTimeout(5000); http.setTimeout(8000);
    if (!http.begin(net, web::source().c_str()) || http.GET() != HTTP_CODE_OK) { http.end(); return false; }
    std::unique_ptr<uint8_t[]> buffer(new uint8_t[1436]);
    for (uint32_t heard = millis(); millis() - heard < 8000;) {
        int n = net.available() ? net.read(buffer.get(), 1436) : 0;
        if (n > 0) { heard = millis(); if (!take(buffer.get(), size_t(n))) break; }
        else if (!net.connected()) break;
        else delay(2);
    }
    http.end();
    return true;
}
void receiveUpdate() {
    HTTPRaw& raw = server.raw();
    if (raw.status == RAW_START) {
        updateCode = 0; incoming.reset();
        if (!settled || !loggedIn() || server.header("X-Cyd") != "1") return server.client().stop();
        startUpdate();
    } else if (raw.status == RAW_WRITE && incoming && !updateCode) {
        storeUpdate(raw.buf, raw.currentSize);
    } else if (raw.status == RAW_ABORTED && incoming) { Update.abort(); incoming.reset(); showUpdate(-1); }
}
void finishUpdate() {
    if (!incoming) return reply(401);
    incoming.reset();
    if (updateCode != 204) { showUpdate(-1); return reply(updateCode ? updateCode : 400); }
    reply(204); delay(500); server.client().stop(); ESP.restart();
}
// New firmware is on trial until this page is running again; otherwise the board goes back to the previous one.
// A crash or a power cut during the trial also goes back.
void settleUpdate() {
    if (settled) return;
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK || state != ESP_OTA_IMG_PENDING_VERIFY) { settled = true; return; }
    if (running && millis() > 20000) { esp_ota_mark_app_valid_cancel_rollback(); settled = true; }
    else if (millis() > cyd::kTrial) esp_ota_mark_app_invalid_rollback_and_reboot();
}
void hidePin() { if (pin) { pin = 0; showPin(0); } }
void routes() {
    static const char* headers[] = {"Cookie", "X-Cyd"};
    server.collectHeaders(headers, 2);
    server.on("/", HTTP_GET, [] {
        server.sendHeader("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
#ifdef CYD_DIAG
        server.sendHeader("X-Free", String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)) + " largest " + heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) + " lowest " + heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#endif
        begin("text/html; charset=utf-8", sizeof kPage - 1); part(kPage, sizeof kPage - 1);
    });
    server.on("/pin", HTTP_POST, [] {
        if (!ours()) return;
        if (pinAsked && millis() - pinAt < cyd::pinWait(pinWrong)) return reply(429);
        pinAsked = true; pinAt = millis(); pinUntil = millis() + 120000; pinTries = 5;
        pin = 100000 + esp_random() % 900000; showPin(pin); reply(204);
    });
    server.on("/login", HTTP_POST, [] {
        if (!ours()) return;
        if (!pin) return reply(403);
        if (server.arg("plain") != String(pin)) { pinWrong++; if (--pinTries <= 0) hidePin(); return reply(403); }
        hidePin(); pinWrong = 0;
        if (!token.length()) for (int i = 0; i < 4; i++) { char h[9]; snprintf(h, sizeof h, "%08x", unsigned(esp_random())); token += h; }
        server.sendHeader("Set-Cookie", "cyd=" + token + "; HttpOnly; SameSite=Strict; Path=/"); reply(204);
    });
    server.on("/messages", HTTP_GET, [] {
        if (!allowed()) return;
        uint32_t after = strtoul(server.arg("after").c_str(), nullptr, 10);
        std::string head = "{\"name\":" + quoted(radio::name()) + ",\"version\":\"" + cyd::kVersion + "\",\"source\":" + quoted(web::source()) + ",\"last\":" + std::to_string(lastId) + ",\"messages\":[";
        auto wanted = [&](const Line& l) { return l.id > after || after > lastId; };
        size_t size = head.size() + 2, count = 0;
        for (auto& l : lines) if (wanted(l)) size += json(l).size() + (count++ ? 1 : 0);
        begin("application/json", size);
        if (!part(head.data(), head.size())) return;
        bool first = true;
        for (auto& l : lines) if (wanted(l)) { std::string s = (first ? "" : ",") + json(l); first = false; if (!part(s.data(), s.size())) return; }
        part("]}", 2);
    });
    server.on("/send", HTTP_POST, [] {
        if (!ours() || !allowed()) return;
        std::string t = cyd::oneLine(server.arg("plain").c_str());
        if (t.find_first_not_of(' ') == std::string::npos || t.size() > cyd::kMaxText || !cyd::cleanText(t)) return reply(400);
        reply(radio::send(t) == SendResult::Ok ? 204 : 409);
    });
    server.on("/name", HTTP_POST, [] {
        if (!ours() || !allowed()) return;
        std::string n = cyd::oneLine(server.arg("plain").c_str());
        if (n.find_first_not_of(' ') == std::string::npos || n.size() > cyd::kMaxName || !cyd::cleanText(n)) return reply(400);
        radio::setName(n); reply(204);
    });
    server.on("/source", HTTP_POST, [] {
        if (!ours() || !allowed()) return;
        std::string s = server.arg("plain").c_str();
        if (!s.empty() && !cyd::goodSource(s)) return reply(400);
        saved.putString("source", s.c_str()); reply(204);
    });
    server.on("/update", HTTP_POST, finishUpdate, receiveUpdate);
    server.onNotFound([] { reply(404); });
}
}  // namespace

namespace web {
void begin(std::function<void(uint32_t)> show, std::function<void(int)> progress) { showPin = std::move(show); showUpdate = std::move(progress); saved.begin("cydweb", false); on = saved.getBool("on", false); routes(); }
void loop() {
    bool want = on && radio::wifiState() == WifiState::Joined;
    if (want != running) {
        running = want;
        if (want) { server.begin(); if (MDNS.begin(radio::hostName().c_str())) MDNS.addService("http", "tcp", 80); }
        else { server.stop(); MDNS.end(); hidePin(); }
    }
    if (running) server.handleClient();
    settleUpdate();
    if (pin && int32_t(millis() - pinUntil) >= 0) hidePin();
}
void add(const std::string& from, const std::string& text, bool mine) {
    if (!on) return;
    lines.push_back({++lastId, from, text, mine});
    size_t kept = 0;
    for (auto& l : lines) kept += l.from.size() + l.text.size() + 60;
    for (; kept > kMaxKept && lines.size() > 1; lines.pop_front()) kept -= lines.front().from.size() + lines.front().text.size() + 60;
}
std::string source() { return saved.getString("source", "").c_str(); }
Found lookForUpdate(std::string& version) {
    uint8_t head[12]; size_t have = 0;
    if (radio::wifiState() != WifiState::Joined) return Found::Nothing;
    download([&](const uint8_t* data, size_t size) { size_t n = std::min(size, sizeof head - have); memcpy(head + have, data, n); have += n; return have < sizeof head; });
    uint32_t code = have == sizeof head ? cyd::firmwareVersion(head) : 0;
    if (!code) return Found::Nothing;
    version = cyd::versionText(code);
    return code > cyd::versionCode(cyd::kVersion) ? Found::Newer : Found::Current;
}
void installUpdate() {
    if (!settled) return showUpdate(-1);
    startUpdate();
    download([](const uint8_t* data, size_t size) { storeUpdate(data, size); return updateCode == 0; });
    incoming.reset();
    if (updateCode == 204) { delay(500); ESP.restart(); }
    Update.abort(); showUpdate(-1);
}
bool enabled() { return on; }
void setEnabled(bool value) { on = value; saved.putBool("on", value); if (!value) { token = ""; lines.clear(); hidePin(); pinWrong = 0; pinAsked = false; } }
std::string address() { return running ? "http://" + radio::hostName() + ".local  (" + WiFi.localIP().toString().c_str() + ")" : ""; }
}  // namespace web
