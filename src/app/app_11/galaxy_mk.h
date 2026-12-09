// Lyrebird song geometry, adapted to the MeowKit display. See THIRD_PARTY.md.
#pragma once
#include <LovyanGFX.hpp>
#include "audio_mk.h"

namespace meow_lyrebird {
class Galaxy {
public:
    Galaxy() = default;
    ~Galaxy();
    Galaxy(const Galaxy&) = delete;
    Galaxy& operator=(const Galaxy&) = delete;
    bool begin(lgfx::LovyanGFX* display, int x, int y, int w, int h);
    void reset();
    void frame(const Snapshot& snapshot);
    void present(); // copy the saved picture without advancing a paused song
    void end();
private:
    struct State;
    State* _state = nullptr;
};
} // namespace meow_lyrebird
