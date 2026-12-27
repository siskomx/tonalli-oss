// SPDX-License-Identifier: GPL-3.0-or-later
// Optional page for a browser on the same Wi-Fi: read, write and rename the board. Off unless turned on here.
// A login needs the PIN shown on the board's screen. The page is plain HTTP, so it is less private than the
// encrypted links: someone able to watch the network's traffic could read it.
#pragma once
#include <functional>
#include <string>

namespace web {
// showPin(0) hides it. showUpdate gets 0 to 100 while new firmware arrives, and -1 if it was refused.
void begin(std::function<void(uint32_t pin)> showPin, std::function<void(int percent)> showUpdate);
void loop();
void add(const std::string& from, const std::string& text, bool mine);
// Updates from a server: an http address of a signed file, saved from the page and used from the board's settings.
enum class Found { Newer, Current, Nothing };
std::string source();                 // empty if none is saved
Found lookForUpdate(std::string& version);  // blocks for a few seconds
void installUpdate();                 // blocks; restarts the board if it worked
bool enabled();
void setEnabled(bool on);
std::string address();  // empty while there is nothing to open
}
