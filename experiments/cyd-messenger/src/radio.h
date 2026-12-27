// SPDX-License-Identifier: GPL-3.0-or-later
// Saved identity, ESP-NOW radio, delivery ticks and the Tonalli links (Bluetooth, Wi-Fi and USB).
#pragma once
#include <functional>
#include <vector>
#include "meshlink.h"

// Here: from Tonalli, and only this board has it so far. Unconfirmed: sent to Tonalli, which did not answer.
enum class Tick { Sending, Delivered, Failed, Unconfirmed, Here };
enum class WifiState { Off, Joining, Joined };
struct RadioEvents {
    std::function<void(int local, const std::string& from, const std::string& text, bool mine)> text;
    std::function<void(int local, Tick tick, int boards, bool tonalli)> tick;  // who confirmed it
    std::function<void(char kind, bool ok, const std::string& text)> answer;  // from Tonalli; not ok: text is a reason
    std::function<void(uint32_t pin)> pin;  // 0: pairing finished
};
enum class SendResult { Ok, NoGroup, Full, Storage };

namespace radio {
void begin(RadioEvents events);
void loop();
SendResult send(const std::string& text);
bool ask(char kind, const std::string& text);  // 'A' AI, 'B' books; false if Tonalli is not connected
std::string hostName();
bool hasGroup();
std::string groupCode();
bool setGroup(const std::string& code);
std::string newCode();
std::string name();
void setName(const std::string& name);
bool longRange();
void setLongRange(bool on);
bool linked();  // Tonalli is connected, by Bluetooth, Wi-Fi or USB
std::vector<std::string> wifiNetworks();  // blocks for a few seconds
void joinWifi(const std::string& network, const std::string& password);  // an empty network turns it off
std::string wifiNetwork();
WifiState wifiState();
bool spanish();
void setSpanish(bool on);
bool loadTouch(uint16_t data[8]);
void saveTouch(const uint16_t data[8]);
int nearby();
}
