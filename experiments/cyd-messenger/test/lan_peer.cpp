// SPDX-License-Identifier: GPL-3.0-or-later
// Acts as a second board from a Windows PC, over home Wi-Fi, to test one board alone.
// Usage: lan_peer.exe <this PC's IPv4 address> [seconds]. It asks for the group code without showing it.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <conio.h>
#include <cstdio>
#include <ctime>
#include <random>
#include "../src/protocol.h"
using namespace cyd;

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8); setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) { puts("Give this PC's IPv4 address."); return 2; }
    std::string typed; printf("Group code: ");
    for (int c; (c = _getch()) != '\r' && c != '\n' && c != EOF;) { if (c == 8) { if (!typed.empty()) { typed.pop_back(); printf("\b \b"); } } else { typed += char(c); putchar('*'); } }
    std::string code = parseCode(typed); puts("");
    if (code.empty()) { puts("That code is not right."); return 2; }
    Key key = keyFromCode(code);

    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in here = {}, all = {}; here.sin_family = all.sin_family = AF_INET; here.sin_port = all.sin_port = htons(kLanPort);
    all.sin_addr.s_addr = INADDR_BROADCAST;
    BOOL yes = 1; DWORD wait = 200;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char*>(&yes), sizeof yes);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char*>(&wait), sizeof wait);
    if (inet_pton(AF_INET, argv[1], &here.sin_addr) != 1 || bind(s, reinterpret_cast<sockaddr*>(&here), sizeof here)) { puts("Cannot use that address."); return 2; }

    std::random_device rnd;  // the system's generator on Windows
    const uint32_t self = 0x10CA1;
    uint32_t counter = uint32_t(time(nullptr));  // always above the last run's
    auto send = [&](Message& m) {
        uint8_t nonce[kNonce], out[kMaxPacket]; for (auto& b : nonce) b = uint8_t(rnd());
        size_t n = seal(out, key, m, nonce);
        sendto(s, reinterpret_cast<char*>(out), int(n), 0, reinterpret_cast<sockaddr*>(&all), sizeof all);
    };
    auto make = [&](uint8_t type, const char* text) { Message m; m.type = type; m.sender = self; m.counter = ++counter; m.text = text; return m; };
    Message hello = make(kHello, "PC"), text = make(kText, "Hola CYD, por Wi-Fi desde la PC"), current = hello;
    ReplayGuard guard; bool delivered = false, received = false; int tries = 0, rejected = 0;
    ULONGLONG start = GetTickCount64(), next = 0, limit = (argc > 2 ? atoi(argv[2]) : 55) * 1000ull;
    while (GetTickCount64() - start < limit) {
        if (!delivered && GetTickCount64() >= next && tries < 40) { current = tries < 3 ? hello : text; send(current); tries++; next = GetTickCount64() + 400; }
        char in[1500]; sockaddr_in from = {}; int size = sizeof from;
        int n = recvfrom(s, in, sizeof in, 0, reinterpret_cast<sockaddr*>(&from), &size);
        if (n <= 0 || from.sin_addr.s_addr == here.sin_addr.s_addr) continue;
        Message m; if (!open(m, key, reinterpret_cast<uint8_t*>(in), size_t(n))) { rejected++; continue; }
        if (m.type == kAck) { if (m.ackTo == self && m.ackCounter == text.counter && !delivered) { delivered = true; puts("PC -> CYD: delivered. Now send a message from the CYD."); } continue; }
        if (m.sender == self) continue;
        Seen seen = guard.check(m.sender, m.counter); if (seen == Seen::Old) continue;
        if (seen == Seen::New) { guard.set(m.sender, m.counter); if (m.type == kHello) printf("Board found: %s\n", m.text.c_str()); else { received = true; printf("CYD -> PC: %s\n", m.text.c_str()); } }
        if (isText(m.type)) { Message a; a.type = kAck; a.sender = self; a.ackTo = m.sender; a.ackCounter = m.counter; send(a); }
    }
    printf("Result: PC to CYD %s, CYD to PC %s, %d packets not from this group\n", delivered ? "OK" : "FAILED", received ? "OK" : "FAILED", rejected);
    return delivered && received ? 0 : 1;
}
