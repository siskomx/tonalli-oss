// The public half of the key that signs this project's released firmware. Not a secret.
// update.ps1 makes your own update_key.h, which is used instead of this one.
#pragma once
constexpr uint8_t kUpdateKey[32] = {243, 22, 82, 72, 115, 61, 116, 179, 19, 177, 234, 182, 135, 150, 251, 139, 99, 69, 38, 117, 45, 64, 28, 190, 123, 240, 38, 148, 44, 204, 241, 181};
