// Physical controls are independent of GPIO and can be checked on the host.
#pragma once
#include <stdint.h>

namespace meow_lyrebird {
struct Actions {
    int bird = 0, volume = 0;
    bool mode = false, pause = false, all = false;
};
class Input {
public:
    // Bits: A, B, Up, Down, Left, Right. Wait for launch keys to release.
    void reset() { *this = Input{}; }
    Actions update(uint8_t keys, uint32_t now) {
        Actions out;
        if (!_armed) { if (!keys) _armed = true; _previous = keys; return out; }
        for (int i = 0; i < 6; ++i) {
            const uint8_t mask = uint8_t(1u << i);
            const bool held = keys & mask, was = _previous & mask;
            if (held && !was) { _since[i] = now; _repeat[i] = now + 420; }
            const uint32_t age = now - _since[i];
            if (i == 0) {
                if (held && age >= 700 && !_allHandled) { out.all = true; _allHandled = true; }
                if (!held && was) { out.mode = !_allHandled; _allHandled = false; }
            } else if (i == 1) {
                // Launcher handles the 1 s exit. Short B acts on release only.
                if (!held && was && age < 1000) out.pause = true;
            } else {
                const bool repeat = held && was && int32_t(now - _repeat[i]) >= 0;
                if (held && (!was || repeat)) {
                    if (repeat) _repeat[i] = now + (i >= 4 ? 90 : 120);
                    const int step = i >= 4 && age >= 2500 ? 10 : 1;
                    if (i == 2) out.volume += 5;
                    if (i == 3) out.volume -= 5;
                    if (i == 4) out.bird -= step;
                    if (i == 5) out.bird += step;
                }
            }
        }
        // Opposing directions cancel, including unequal repeat deadlines.
        if ((keys & 12) == 12) out.volume = 0;
        if ((keys & 48) == 48) out.bird = 0;
        _previous = keys;
        return out;
    }
private:
    bool _armed = false, _allHandled = false;
    uint8_t _previous = 0;
    uint32_t _since[6]{}, _repeat[6]{};
};
} // namespace meow_lyrebird
