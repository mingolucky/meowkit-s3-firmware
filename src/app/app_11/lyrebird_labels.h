#pragma once
#include <stddef.h>
#include <stdint.h>

namespace meow_lyrebird {
// MK's large built-in LCD font is ASCII. Keep accented names legible using
// their base letters; the original UTF-8 corpus and audio snapshot stay intact.
inline void displayLabel(const char* text, char* out, size_t capacity) {
    if (!capacity) return;
    size_t n = 0;
    const auto* p = reinterpret_cast<const uint8_t*>(text);
    while (*p && n + 1 < capacity) {
        uint16_t code = *p++;
        if (code >= 0xC2 && code <= 0xDF && (*p & 0xC0) == 0x80)
            code = uint16_t(((code & 31) << 6) | (*p++ & 63));
        char c = '?';
        if (code >= 32 && code < 127) c = char(code);
        else switch (code) {
        case 0xE1: case 0xE3: c = 'a'; break;
        case 0xE9: c = 'e'; break;
        case 0xED: case 0x12B: c = 'i'; break;
        case 0xF1: c = 'n'; break;
        case 0xF3: case 0xF4: case 0x14D: c = 'o'; break;
        case 0xFA: case 0xFC: c = 'u'; break;
        }
        out[n++] = c;
    }
    out[n] = '\0';
}
} // namespace meow_lyrebird
