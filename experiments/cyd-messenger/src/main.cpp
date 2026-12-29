// SPDX-License-Identifier: GPL-3.0-or-later
// Touch interface. Everything here runs in the Arduino loop task, as do the radio events.
#include <Arduino.h>
#include <lvgl.h>
#include "display.h"
#include "radio.h"
#include "strings.h"
#include "firmware.h"
#include "touchsetup.h"
#include "web.h"

LV_FONT_DECLARE(font_cyd_16)
LV_FONT_DECLARE(font_cyd_20)

namespace {
Display lcd;
const Strings* S = &kEnglish;
lv_obj_t *home, *list, *input, *keys, *quickRow, *status;
lv_obj_t* pinBox = nullptr;
uint8_t drawBuffer[board::kWide * 12 * 2];
constexpr uint32_t kMaxShown = 20;  // Wi-Fi and Bluetooth leave little memory
const lv_color_t kGreen = LV_COLOR_MAKE(0x42, 0x43, 0x20), kCream = LV_COLOR_MAKE(0xF6, 0xED, 0xDB), kInk = LV_COLOR_MAKE(0x18, 0x20, 0x35);

const char* const kLower[] = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n", "a", "s", "d", "f", "g", "h", "j", "k", "l", "ñ", "\n",
    "ABC", "z", "x", "c", "v", "b", "n", "m", LV_SYMBOL_BACKSPACE, "\n", "á", "é", "í", "ó", "ú", "ü", ",", ".", "¿", "?", "\n", "1#", " ", LV_SYMBOL_OK, ""};
const char* const kUpper[] = {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n", "A", "S", "D", "F", "G", "H", "J", "K", "L", "Ñ", "\n",
    "abc", "Z", "X", "C", "V", "B", "N", "M", LV_SYMBOL_BACKSPACE, "\n", "Á", "É", "Í", "Ó", "Ú", "Ü", ",", ".", "¡", "!", "\n", "1#", " ", LV_SYMBOL_OK, ""};
const char* const kDigits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n", "@", "#", "$", "%", "&", "*", "-", "+", "(", ")", "\n",
    "abc", "/", ":", ";", "=", "_", "'", "\"", LV_SYMBOL_BACKSPACE, "\n", "¿", "?", "¡", "!", ",", ".", "<", ">", "[", "]", "\n", "ABC", " ", LV_SYMBOL_OK, ""};
#define W(n) lv_buttonmatrix_ctrl_t(n)
const lv_buttonmatrix_ctrl_t kKeySizes[] = {W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1),
    W(3), W(2), W(2), W(2), W(2), W(2), W(2), W(2), W(3), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(1), W(2), W(5), W(3)};

void text(lv_obj_t* label, const std::string& s) { lv_label_set_text(label, s.c_str()); }
lv_obj_t* button(lv_obj_t* parent, const char* label, lv_event_cb_t onClick, void* data = nullptr, bool strong = false) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_style_bg_color(b, strong ? kGreen : lv_color_white(), 0);
    lv_obj_set_style_text_color(b, strong ? lv_color_white() : kGreen, 0);
    lv_obj_set_style_border_color(b, kGreen, 0); lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, onClick, LV_EVENT_CLICKED, data);
    lv_obj_t* l = lv_label_create(b); lv_label_set_text(l, label); lv_obj_center(l);
    return b;
}
lv_obj_t* screen() {
    lv_obj_t* s = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(s, kCream, 0); lv_obj_set_style_text_color(s, kInk, 0);
    lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_all(s, 6, 0); lv_obj_set_style_pad_row(s, 6, 0);
    return s;
}
void show(lv_obj_t* s) {
    lv_obj_t* old = lv_screen_active(); lv_screen_load(s);
    if (old != s && old != home) lv_obj_delete_async(old);
}
void goHome(lv_event_t* = nullptr);
void buildHome();
void openSettings(lv_event_t* = nullptr);

lv_obj_t* keyboard(lv_obj_t* parent) {
    lv_obj_t* k = lv_keyboard_create(parent);
    lv_keyboard_set_map(k, LV_KEYBOARD_MODE_TEXT_LOWER, kLower, kKeySizes);
    lv_keyboard_set_map(k, LV_KEYBOARD_MODE_TEXT_UPPER, kUpper, kKeySizes);
    lv_keyboard_set_map(k, LV_KEYBOARD_MODE_SPECIAL, kDigits, kKeySizes);
    lv_keyboard_set_mode(k, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_set_size(k, lv_pct(100), board::kKeyboard); lv_obj_set_style_pad_all(k, 2, 0); lv_obj_set_style_pad_gap(k, 3, 0);
    return k;
}
// The limit is in bytes because accented letters take two.
void limitBytes(lv_event_t* e) {
    lv_obj_t* t = lv_event_get_target_obj(e); size_t limit = size_t(lv_event_get_user_data(e));
    while (strlen(lv_textarea_get_text(t)) > limit) lv_textarea_delete_char(t);
}

// ---- Small dialogs
void closeBox(lv_event_t* e) { lv_msgbox_close(static_cast<lv_obj_t*>(lv_event_get_user_data(e))); }
void notice(const std::string& message) {
    lv_obj_t* box = lv_msgbox_create(nullptr); lv_msgbox_add_text(box, message.c_str());
    lv_obj_add_event_cb(lv_msgbox_add_footer_button(box, "OK"), closeBox, LV_EVENT_CLICKED, box);
}
void (*later)() = nullptr;  // work too long, or too deep in memory, for a button's own handler
void (*onYes)() = nullptr;
void ask(const char* message, void (*yes)()) {
    onYes = yes;
    lv_obj_t* box = lv_msgbox_create(nullptr); lv_msgbox_add_text(box, message);
    lv_obj_add_event_cb(lv_msgbox_add_footer_button(box, S->cancel), closeBox, LV_EVENT_CLICKED, box);
    lv_obj_add_event_cb(lv_msgbox_add_footer_button(box, S->yes), [](lv_event_t* e) { closeBox(e); onYes(); }, LV_EVENT_CLICKED, box);
}

// ---- Typing something on its own screen
bool (*onTyped)(const std::string&) = nullptr;
void (*afterTyping)(lv_event_t*) = nullptr;
void typeScreen(const char* title, const std::string& value, size_t limit, bool upper, bool (*done)(const std::string&), void (*after)(lv_event_t*) = openSettings) {
    onTyped = done; afterTyping = after;
    lv_obj_t* s = screen();
    button(s, S->back, after);
    lv_obj_t* l = lv_label_create(s); lv_label_set_text(l, title); lv_obj_set_style_text_font(l, &font_cyd_20, 0);
    lv_obj_t* t = lv_textarea_create(s); lv_textarea_set_one_line(t, true); lv_obj_set_width(t, lv_pct(100)); lv_textarea_set_text(t, value.c_str());
    lv_obj_add_event_cb(t, limitBytes, LV_EVENT_VALUE_CHANGED, reinterpret_cast<void*>(limit));
    lv_obj_t* gap = lv_obj_create(s); lv_obj_remove_style_all(gap); lv_obj_set_flex_grow(gap, 1);
    lv_obj_t* k = keyboard(s); lv_keyboard_set_textarea(k, t); if (upper) lv_keyboard_set_mode(k, LV_KEYBOARD_MODE_TEXT_UPPER);
    lv_obj_add_event_cb(t, [](lv_event_t* e) { std::string v = lv_textarea_get_text(lv_event_get_target_obj(e)); if (onTyped(v)) afterTyping(nullptr); }, LV_EVENT_READY, nullptr);
    show(s);
}

// ---- Alerts: the screen, the red light and the speaker connector if there is one, until someone taps OK or 30 seconds pass
#if !CONFIG_IDF_TARGET_ESP32C5
constexpr int kSpeaker = 26, kSpeakerOff = 4, kRed = 22;  // the amplifier and the lights are on at low level
#endif
uint32_t alertUntil = 0; bool alertLoud = false;
#if CONFIG_IDF_TARGET_ESP32C5
void sound(bool loud) { if (loud == alertLoud) return; alertLoud = loud; rgbLedWrite(board::kColorLight, loud ? 60 : 0, 0, 0); }
void beginAlerts() { rgbLedWrite(board::kColorLight, 0, 0, 0); }
#else
void sound(bool loud) { if (loud == alertLoud) return; alertLoud = loud; digitalWrite(kSpeakerOff, !loud); digitalWrite(kRed, !loud); ledcWriteTone(kSpeaker, loud ? 2300 : 0); }
void beginAlerts() {
    for (int p : {kSpeakerOff, kRed, 16, 17}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
    ledcAttach(kSpeaker, 2300, 8); ledcWriteTone(kSpeaker, 0);
}
#endif
void alertTick() { if (!alertUntil) return; if (int32_t(millis() - alertUntil) >= 0) { alertUntil = 0; sound(false); } else sound(millis() / 350 % 2); }
void alert(const std::string& who, const std::string& message) {
    alertUntil = (millis() + 30000) | 1;
    lv_obj_t* box = lv_msgbox_create(nullptr); lv_obj_set_style_bg_color(box, lv_color_make(0xFF, 0xD9, 0xD2), 0);
    lv_msgbox_add_title(box, who.c_str());
    lv_obj_set_style_text_font(lv_msgbox_add_text(box, message.c_str()), &font_cyd_20, 0);
    lv_obj_add_event_cb(lv_msgbox_add_footer_button(box, "OK"), [](lv_event_t* e) { alertUntil = 0; sound(false); closeBox(e); }, LV_EVENT_CLICKED, box);
}

// ---- Messages
cyd::Place here; bool hereKnown = false;  // from the linked phone, which has the GPS
std::string shown(const std::string& from, const std::string& body, bool mine) {
    cyd::Place p; if (!cyd::parsePlace(body, p)) return body;
    if (mine || from == S->phone) { here = p; hereKnown = true; return S->sentPlace; }
    char s[64];
    if (!hereKnown) snprintf(s, sizeof s, "%.5f, %.5f", p.lat, p.lon);
    else { double m = cyd::metersBetween(here, p); const char* way = S->points[cyd::eighthTowards(here, p)];
           if (m < 1000) snprintf(s, sizeof s, "%d m %s", int(m), way); else snprintf(s, sizeof s, "%.1f km %s", m / 1000, way); }
    return s;
}
std::string nameFor(const std::string& from, bool mine) { return !mine ? from : from == "me" ? S->me : S->phone; }
void addMessage(int local, const std::string& from, const std::string& raw, bool mine) {
    std::string body = shown(from, raw, mine);
    web::add(nameFor(from, mine), body, mine);
    if (from != "me" && cyd::isAlert(raw)) alert(nameFor(from, mine), raw.substr(3));
    while (lv_obj_get_child_count(list) >= kMaxShown) lv_obj_delete(lv_obj_get_child(list, 0));
    lv_obj_t* b = lv_obj_create(list);
    lv_obj_set_size(b, lv_pct(86), LV_SIZE_CONTENT); lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(b, 7, 0); lv_obj_set_style_pad_row(b, 2, 0); lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, mine ? lv_color_make(0xDD, 0xE4, 0xC0) : lv_color_white(), 0);
    if (mine) lv_obj_set_style_margin_left(b, board::kWide * 38 / 320, 0);
    lv_obj_t* who = lv_label_create(b); text(who, nameFor(from, mine)); lv_obj_set_style_text_opa(who, LV_OPA_60, 0);
    lv_obj_t* t = lv_label_create(b); lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP); lv_obj_set_width(t, lv_pct(100)); text(t, body);
    if (local) {
        lv_obj_set_user_data(b, reinterpret_cast<void*>(intptr_t(local)));
        lv_obj_t* tick = lv_label_create(b); lv_label_set_text(tick, S->sending); lv_obj_set_style_text_opa(tick, LV_OPA_60, 0);
    }
    lv_obj_scroll_to_view(b, LV_ANIM_OFF);
}
void setTick(int local, Tick state, int boards, bool tonalli) {
    for (int i = int(lv_obj_get_child_count(list)) - 1; i >= 0; i--) {
        lv_obj_t* b = lv_obj_get_child(list, i);
        if (intptr_t(lv_obj_get_user_data(b)) != local) continue;
        lv_obj_t* l = lv_obj_get_child(b, 2);
        bool bad = state == Tick::Failed || state == Tick::Unconfirmed;
        std::string label = state == Tick::Sending ? S->sending : std::string(bad ? LV_SYMBOL_WARNING " " : LV_SYMBOL_OK " ") + (state == Tick::Delivered ? S->delivered : state == Tick::Here ? S->here : state == Tick::Failed ? S->failed : S->unconfirmed);
        if (state == Tick::Delivered) label += std::string(": ") + (tonalli ? S->phone : "") + (tonalli && boards ? " + " : "") + (boards ? std::to_string(boards) + " CYD" : "");
        text(l, label);
        lv_obj_set_style_text_color(l, bad ? lv_palette_darken(LV_PALETTE_RED, 2) : lv_color_black(), 0); lv_obj_set_style_text_opa(l, bad ? LV_OPA_COVER : LV_OPA_60, 0);
        return;
    }
}
bool sendNow(const std::string& body) {
    if (body.find_first_not_of(' ') == std::string::npos) return false;
    switch (radio::send(body)) {
        case SendResult::Ok: return true;
        case SendResult::NoGroup: openSettings(); notice(S->noGroup); return false;
        case SendResult::Full: notice(S->full); return false;
        default: notice(S->storage); return false;
    }
}
void typing(bool on) {
    if (on) { lv_obj_remove_flag(keys, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(quickRow, LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_add_flag(keys, LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(quickRow, LV_OBJ_FLAG_HIDDEN); }
    lv_obj_update_layout(home); lv_obj_scroll_to_y(list, LV_COORD_MAX, LV_ANIM_OFF);
}
void sendTyped(lv_event_t*) { if (sendNow(lv_textarea_get_text(input))) { lv_textarea_set_text(input, ""); typing(false); } }
void gotAnswer(char kind, bool ok, const std::string& t) {
    std::string body = ok ? t : t == "off" ? S->asksOff : t == "model" ? S->noModel : t == "none" ? S->nothing : S->busy;
    addMessage(0, kind == 'A' ? S->ai : S->books, body, false);
}
void findUpdate() {
    lv_obj_t* box = lv_msgbox_create(nullptr); lv_msgbox_add_text(box, S->finding); lv_refr_now(nullptr);
    std::string version; web::Found found = web::lookForUpdate(version);
    lv_msgbox_close(box);
    if (found == web::Found::Newer) ask((std::string(S->newer) + " " + version).c_str(), [] { later = web::installUpdate; });
    else notice(found == web::Found::Current ? S->current : S->noUpdate);
}
void askScreen(char kind) {
    if (!radio::linked()) return notice(S->needTonalli);
    static char asked; asked = kind;
    typeScreen(kind == 'A' ? S->askAi : S->askBooks, "", cyd::kMaxText - 1, false, [](const std::string& v) {
        if (v.find_first_not_of(' ') == std::string::npos) return false;
        if (!radio::ask(asked, v)) { notice(S->needTonalli); return false; }
        addMessage(0, "me", v, true); addMessage(0, asked == 'A' ? S->ai : S->books, S->thinking, false);
        return true;
    }, goHome);
}
void refreshStatus() {
    std::string s = radio::name();
    if (radio::linked()) s += "  -  Tonalli";
    if (radio::hasGroup() && (radio::nearby() || !radio::linked())) s += "  -  " + std::to_string(radio::nearby()) + " " + S->people;
    if (radio::wifiState() == WifiState::Joined) s += "  -  Wi-Fi";
    if (s != lv_label_get_text(status)) text(status, s);
}
void buildHome() {  // also used to change language; keeps no messages, so it runs only at start and on that change
    lv_obj_t* old = home;
    home = screen();
    lv_obj_t* top = lv_obj_create(home); lv_obj_remove_style_all(top); lv_obj_set_size(top, lv_pct(100), 40);
    status = lv_label_create(top); lv_obj_align(status, LV_ALIGN_LEFT_MID, 4, 0); lv_obj_set_width(status, board::kWide - 80); lv_label_set_long_mode(status, LV_LABEL_LONG_DOT); lv_label_set_text(status, "");
    lv_obj_align(button(top, LV_SYMBOL_SETTINGS, openSettings), LV_ALIGN_RIGHT_MID, 0, 0);
    list = lv_obj_create(home); lv_obj_set_width(list, lv_pct(100)); lv_obj_set_flex_grow(list, 1); lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(list, 0, 0); lv_obj_set_style_pad_all(list, 0, 0);
    quickRow = lv_obj_create(home); lv_obj_remove_style_all(quickRow); lv_obj_set_size(quickRow, lv_pct(100), LV_SIZE_CONTENT); lv_obj_set_flex_flow(quickRow, LV_FLEX_FLOW_ROW_WRAP); lv_obj_set_style_pad_gap(quickRow, 6, 0);
    for (auto q : S->quick) button(quickRow, q, [](lv_event_t* e) { sendNow(static_cast<const char*>(lv_event_get_user_data(e))); }, const_cast<char*>(q));
    button(quickRow, S->ai, [](lv_event_t*) { askScreen('A'); }, nullptr, true);
    button(quickRow, S->books, [](lv_event_t*) { askScreen('B'); }, nullptr, true);
    lv_obj_t* row = lv_obj_create(home); lv_obj_remove_style_all(row); lv_obj_set_size(row, lv_pct(100), 44); lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(row, 6, 0);
    input = lv_textarea_create(row); lv_textarea_set_one_line(input, true); lv_obj_set_flex_grow(input, 1); lv_textarea_set_placeholder_text(input, S->write);
    lv_obj_add_event_cb(input, limitBytes, LV_EVENT_VALUE_CHANGED, reinterpret_cast<void*>(cyd::kMaxText));
    lv_obj_add_event_cb(input, [](lv_event_t*) { typing(true); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(input, sendTyped, LV_EVENT_READY, nullptr);
    button(row, LV_SYMBOL_OK, sendTyped, nullptr, true);
    keys = keyboard(home); lv_keyboard_set_textarea(keys, input); lv_obj_add_flag(keys, LV_OBJ_FLAG_HIDDEN);
    if (board::kSmall) for (uint32_t i = 0; i < lv_obj_get_child_count(quickRow); i++) lv_obj_set_style_pad_hor(lv_obj_get_child(quickRow, i), 5, 0);
    refreshStatus();
    if (old) lv_obj_delete(old);
}
void goHome(lv_event_t*) { typing(false); show(home); refreshStatus(); }

// ---- Settings
void showCode() { notice(std::string(S->codeHelp) + "\n\n" + radio::groupCode()); }
void create() { if (radio::setGroup(radio::newCode())) { openSettings(); showCode(); } else notice(S->storage); }
void join() {
    typeScreen(S->joinGroup, "", 30, true, [](const std::string& v) { if (radio::setGroup(v)) return true; notice(S->badCode); return false; });
}
void toggle(lv_obj_t* parent, const char* label, bool on, lv_event_cb_t changed) {
    lv_obj_t* row = lv_obj_create(parent); lv_obj_remove_style_all(row); lv_obj_set_size(row, lv_pct(100), 40);
    lv_obj_t* l = lv_label_create(row); lv_label_set_text(l, label); lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t* s = lv_switch_create(row); lv_obj_align(s, LV_ALIGN_RIGHT_MID, 0, 0); if (on) lv_obj_add_state(s, LV_STATE_CHECKED);
    lv_obj_add_event_cb(s, changed, LV_EVENT_VALUE_CHANGED, nullptr);
}
bool isOn(lv_event_t* e) { return lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED); }
void calibrate() {
    uint16_t d[8]; touchsetup::run(lcd, d); radio::saveTouch(d);
    lv_obj_invalidate(lv_screen_active());
}
std::string network;  // the one being joined
void openWifi(lv_event_t*) {
    lv_obj_t* s = screen(); show(s);
    button(s, S->back, openSettings, nullptr, true);
    lv_obj_t* l = lv_label_create(s); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); lv_obj_set_width(l, lv_pct(100)); lv_label_set_text(l, S->wifiSearch);
    lv_refr_now(nullptr);
    auto found = radio::wifiNetworks();
    lv_label_set_text(l, found.empty() ? S->wifiNone : "Wi-Fi 2.4 GHz");
    if (radio::wifiState() != WifiState::Off) button(s, S->wifiStop, [](lv_event_t*) { radio::joinWifi("", ""); openSettings(); });
    for (auto& n : found) button(s, n.c_str(), [](lv_event_t* e) {
        network = lv_label_get_text(lv_obj_get_child(lv_event_get_target_obj(e), 0));
        typeScreen(S->wifiPassword, "", 63, false, [](const std::string& v) { radio::joinWifi(network, v); return true; });
    });
}
std::string wifiLabel() {
    WifiState w = radio::wifiState();
    return w == WifiState::Off ? S->wifiOff : "Wi-Fi: " + radio::wifiNetwork() + ", " + (w == WifiState::Joined ? S->wifiJoined : S->wifiJoining);
}
void openSettings(lv_event_t*) {
    lv_obj_t* s = screen();
    button(s, S->back, goHome, nullptr, true);
    if (!radio::hasGroup()) { lv_obj_t* l = lv_label_create(s); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); lv_obj_set_width(l, lv_pct(100)); lv_label_set_text(l, S->noGroup); }
    if (radio::hasGroup()) button(s, S->showCode, [](lv_event_t*) { showCode(); });
    button(s, S->newGroup, [](lv_event_t*) { if (radio::hasGroup()) ask(S->replaceGroup, create); else create(); });
    button(s, S->joinGroup, [](lv_event_t*) { if (radio::hasGroup()) ask(S->replaceGroup, join); else join(); });
    button(s, (std::string(S->name) + ": " + radio::name()).c_str(), [](lv_event_t*) {
        typeScreen(S->name, radio::name(), cyd::kMaxName, false, [](const std::string& v) { radio::setName(v); return true; }); });
    lv_obj_t* w = button(s, wifiLabel().c_str(), openWifi);
    lv_obj_t* wl = lv_obj_get_child(w, 0); lv_label_set_long_mode(wl, LV_LABEL_LONG_DOT); lv_obj_set_style_max_width(wl, board::kWide - 50, 0);
    lv_timer_t* fresh = lv_timer_create([](lv_timer_t* t) { text(static_cast<lv_obj_t*>(lv_timer_get_user_data(t)), wifiLabel()); }, 1000, wl);
    lv_obj_add_event_cb(w, [](lv_event_t* e) { lv_timer_delete(static_cast<lv_timer_t*>(lv_event_get_user_data(e))); }, LV_EVENT_DELETE, fresh);
    if (!web::source().empty()) button(s, S->findUpdate, [](lv_event_t*) { later = findUpdate; });
    toggle(s, S->webPage, web::enabled(), [](lv_event_t* e) { web::setEnabled(isOn(e)); });
    lv_obj_t* a = lv_label_create(s); lv_label_set_long_mode(a, LV_LABEL_LONG_WRAP); lv_obj_set_width(a, lv_pct(100)); lv_label_set_text(a, "");
    lv_timer_t* where = lv_timer_create([](lv_timer_t* t) { std::string w = web::address(); text(static_cast<lv_obj_t*>(lv_timer_get_user_data(t)), w.empty() ? w : std::string(S->webHelp) + " " + w); }, 1000, a);
    lv_obj_add_event_cb(a, [](lv_event_t* e) { lv_timer_delete(static_cast<lv_timer_t*>(lv_event_get_user_data(e))); }, LV_EVENT_DELETE, where);
    toggle(s, S->longRange, radio::longRange(), [](lv_event_t* e) { radio::setLongRange(isOn(e)); });
    button(s, S->language, [](lv_event_t*) { radio::setSpanish(!radio::spanish()); S = radio::spanish() ? &kSpanish : &kEnglish; buildHome(); openSettings(); });
    button(s, S->calibrate, [](lv_event_t*) { calibrate(); });
    lv_obj_t* v = lv_label_create(s); lv_label_set_text_fmt(v, "%s  -  %u KB", cyd::kVersion, unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024)); lv_obj_set_style_text_opa(v, LV_OPA_60, 0);
    show(s);
}
void showPin(uint32_t pin) {
    if (pinBox) { lv_msgbox_close(pinBox); pinBox = nullptr; }
    if (!pin) return;
    pinBox = lv_msgbox_create(nullptr); lv_msgbox_add_text(pinBox, S->pin);
    lv_obj_t* l = lv_msgbox_add_text(pinBox, ""); lv_label_set_text_fmt(l, "%06u", unsigned(pin)); lv_obj_set_style_text_font(l, &font_cyd_20, 0);
}
// The main loop waits while firmware arrives, so this draws the screen itself.
void showUpdate(int percent) {
    static lv_obj_t *box = nullptr, *label = nullptr;
    if (percent < 0) { if (box) lv_msgbox_close(box); box = nullptr; return notice(S->updateFailed); }
    if (!box) { box = lv_msgbox_create(nullptr); lv_msgbox_add_text(box, S->updating); label = lv_msgbox_add_text(box, ""); lv_obj_set_style_text_font(label, &font_cyd_20, 0); }
    lv_label_set_text_fmt(label, "%d %%", percent); lv_refr_now(nullptr);
}
}  // namespace

void setup() {
    beginAlerts(); lcd.init(); lcd.setBrightness(180);
    radio::begin({addMessage, setTick, gotAnswer, showPin}); web::begin(showPin, showUpdate);
    S = radio::spanish() ? &kSpanish : &kEnglish;
    uint16_t touch[8]; pinMode(board::kBoot, INPUT_PULLUP);
    if (radio::loadTouch(touch)) lcd.setTouchCalibrate(touch); else { touchsetup::run(lcd, touch); radio::saveTouch(touch); }

    lv_init(); lv_tick_set_cb([]() -> uint32_t { return millis(); });
    lv_display_t* d = lv_display_create(board::kWide, board::kHigh);
    lv_display_set_buffers(d, drawBuffer, nullptr, sizeof drawBuffer, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, [](lv_display_t* disp, const lv_area_t* a, uint8_t* px) {
        lcd.pushImage(a->x1, a->y1, lv_area_get_width(a), lv_area_get_height(a), reinterpret_cast<lgfx::rgb565_t*>(px));
        lv_display_flush_ready(disp);
    });
    lv_indev_t* in = lv_indev_create(); lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, [](lv_indev_t*, lv_indev_data_t* data) {
        uint16_t x, y;
        if (lcd.getTouch(&x, &y)) { data->point.x = x; data->point.y = y; data->state = LV_INDEV_STATE_PRESSED; } else data->state = LV_INDEV_STATE_RELEASED;
    });
    buildHome(); lv_screen_load(home);
    if (!radio::hasGroup()) openSettings();
}
void loop() {
    radio::loop(); web::loop(); alertTick();
    if (later) { auto run = later; later = nullptr; run(); }
    static uint32_t next = 0, held = 0;
    if (int32_t(millis() - next) >= 0) { next = millis() + 1000; refreshStatus(); }
    // Hold the BOOT button for 3 seconds if touch is too far off to reach the setting.
    if (digitalRead(board::kBoot)) held = 0; else if (!held) held = millis() | 1; else if (millis() - held > 3000) { held = 0; calibrate(); }
    lv_timer_handler(); delay(3);
}
