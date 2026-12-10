#pragma once
#include "audio_meter_dsp.h"
#include <LovyanGFX.hpp>
#include <cstddef>
#include <cstdint>

namespace audio_meter::view {
class Particles {
public:
    Particles() = default;
    Particles(const Particles&) = delete;
    Particles& operator=(const Particles&) = delete;
    ~Particles() { end(); }

    bool begin();
    void end();
    void reset();
    void render(LGFX_Sprite& canvas, const AudioFrame& frame, bool live, float dt);
    uint16_t sparks() const { return _visible; }
    uint8_t lowPercent() const { return static_cast<uint8_t>(_low * 100.0f + 0.5f); }
    uint8_t highPercent() const { return static_cast<uint8_t>(_high * 100.0f + 0.5f); }

private:
    struct Spark {
        float height, velocity;
        int16_t x, z; // Fixed-point emitter coordinates, 1/64 pixel.
        uint16_t seed;
    };
    static constexpr size_t capacity = 14000;
    static constexpr int baseY = 166, sceneHeight = 192;
    static constexpr int topPadding = 8, shades = 32;
    Spark* _pool = nullptr;
    uint8_t* _density = nullptr;
    uint16_t* _palette = nullptr;
    uint16_t _rim[265] = {}; // Ellipse half-height, 1/256 pixel.
    size_t _count = 0;
    uint16_t _visible = 0;
    uint32_t _random = 0x93A75B41u;
    float _low = 0, _high = 0, _emission = 0;

    float random();
    void spawn(unsigned group, float strength);
    void ring(uint16_t* pixels, bool front) const;
};
} // namespace audio_meter::view
