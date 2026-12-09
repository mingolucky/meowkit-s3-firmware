#include "audio_meter_particles.h"
#include "audio_meter_type.h"
#include <esp32-hal-psram.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace audio_meter::view {
namespace {
constexpr uint32_t background = 0xE4E6E5u, labelColor = 0x777D7Du, valueColor = 0x202626u;
constexpr float gravity = 210.0f;

uint16_t pixel(uint32_t rgb) {
    const uint16_t p = ((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 31);
    return (p >> 8) | (p << 8); // LGFX's native sprite byte order.
}
uint32_t mix(uint32_t a, uint32_t b, float amount) {
    uint32_t result = 0;
    for (int shift : {0, 8, 16}) {
        const int av = (a >> shift) & 255, bv = (b >> shift) & 255;
        result |= static_cast<uint32_t>(av + (bv - av) * amount + 0.5f) << shift;
    }
    return result;
}
void rimPixel(uint16_t* pixels, int x, int y, unsigned alpha) {
    auto& dst = pixels[y * 320 + x];
    const uint16_t p = (dst >> 8) | (dst << 8);
    const unsigned inv = 255 - alpha;
    const unsigned r = (6 * alpha + (p >> 11) * inv) / 255;
    const unsigned g = (10 * alpha + ((p >> 5) & 63) * inv) / 255;
    const unsigned b = (14 * alpha + (p & 31) * inv) / 255;
    const uint16_t out = (r << 11) | (g << 5) | b;
    dst = (out >> 8) | (out << 8);
}
void pairLabel(LGFX_Sprite& c, const char* left, const char* right, int x) {
    type::draw(c, left, x, 202, labelColor, background);
    x += type::width(left);
    c.fillRect(x + 6, 209, 2, 2, labelColor);
    type::draw(c, right, x + 14, 202, labelColor, background);
}
} // namespace

bool Particles::begin() {
    end();
    constexpr size_t densityBytes = 320 * sceneHeight;
    _pool = static_cast<Spark*>(ps_malloc(capacity * sizeof(Spark)
        + densityBytes + sceneHeight * shades * sizeof(uint16_t)));
    if (!_pool) return false;
    _density = reinterpret_cast<uint8_t*>(_pool + capacity);
    _palette = reinterpret_cast<uint16_t*>(_density + densityBytes);
    for (int x = -132; x <= 132; ++x)
        _rim[x + 132] = 14.0f * 256.0f * std::sqrt(std::max(0.0f, 1 - x * x / 17424.0f));
    for (int y = 0; y < sceneHeight; ++y) {
        const float lift = std::clamp((baseY - y) / static_cast<float>(baseY), 0.0f, 1.0f);
        const uint32_t blue = lift < 0.18f
            ? mix(0x3D3A8Fu, 0x2B6CB8u, lift / 0.18f)
            : mix(0x2B6CB8u, 0xD1DBDEu, (lift - 0.18f) / 0.82f);
        for (int n = 0; n < shades; ++n)
            _palette[y * shades + n] = pixel(mix(background, blue, 1 - std::exp(-n * 0.20f)));
    }
    reset();
    return true;
}

void Particles::end() {
    std::free(_pool);
    _pool = nullptr;
    _density = nullptr;
    _palette = nullptr;
    _count = _visible = 0;
    _low = _high = _emission = 0;
}

float Particles::random() {
    _random ^= _random << 13;
    _random ^= _random >> 17;
    _random ^= _random << 5;
    return (_random >> 8) * (1.0f / 16777216.0f);
}

void Particles::spawn(unsigned group, float strength) {
    if (_count == capacity) return;
    auto& p = _pool[_count++];
    const float spread = group == 1 ? 46.0f : 24.0f;
    const float offset = (random() + random() - 1) * spread;
    const float x = group == 0 ? (random() * 2 - 1) * 132
        : offset + (group == 1 ? (random() < 0.5f ? -77.0f : 77.0f) : 0);
    const int ix = std::clamp(static_cast<int>(x) + 132, 0, 264);
    p.x = x * 64;
    p.z = (random() * 2 - 1) * (_rim[ix] / 4.0f);
    p.seed = static_cast<uint16_t>(random() * 65536);
    p.height = 0;
    const float shape = 1 - 0.55f * offset * offset / (spread * spread);
    p.velocity = group == 0 ? 14 + 60 * random()
        : (group == 1 ? 32 + 440 * strength : 20 + 250 * strength)
            * shape * (0.68f + 0.45f * random());
    // Compress the tallest launches smoothly into the available headroom.
    const float headroom = baseY + p.z / 64.0f - topPadding;
    const float height = p.velocity * p.velocity / (2 * gravity);
    const float knee = headroom * 0.8f;
    if (height > knee) {
        const float room = headroom - knee, excess = height - knee;
        p.velocity = std::sqrt(2 * gravity * (knee + room * excess / (room + excess)));
    }
}

void Particles::reset() {
    _count = _visible = 0;
    _low = _high = _emission = 0;
    _random = 0x93A75B41u;
    if (!_pool) return;
    // Start with the same quiet emitter dust as the reference's idle frame.
    for (int i = 0; i < 512; ++i) {
        spawn(0, 0);
        auto& p = _pool[_count - 1];
        const float age = random() * 2 * p.velocity / gravity;
        p.height = p.velocity * age - 0.5f * gravity * age * age;
        p.velocity -= gravity * age;
    }
}

void Particles::ring(uint16_t* pixels, bool front) const {
    for (int i = 0; i < 265; ++i) {
        const int qy = baseY * 256 + (front ? _rim[i] : -_rim[i]);
        const int y = qy >> 8;
        const unsigned fraction = qy & 255, opacity = front ? 244 : 224;
        rimPixel(pixels, i + 36, y - 1, opacity * (256 - fraction) / 512);
        rimPixel(pixels, i + 36, y, opacity);
        rimPixel(pixels, i + 36, y + 1, opacity * (256 + fraction) / 512);
    }
}

void Particles::render(LGFX_Sprite& canvas, const AudioFrame& frame, bool live, float dt) {
    auto* pixels = static_cast<uint16_t*>(canvas.getBuffer());
    if (!_pool || !pixels) return;
    dt = std::clamp(dt, 0.001f, 0.06f);
    float low = 0, high = 0;
    if (live) {
        for (size_t i = 0; i < kSpectrumBands; ++i)
            (i < 9 ? low : high) += std::clamp(frame.spectrum[i], 0.0f, 1.0f);
        low /= 9;
        high /= kSpectrumBands - 9;
    }
    _low += (low - _low) * (1 - std::exp(-dt / (low > _low ? 0.045f : 0.16f)));
    _high += (high - _high) * (1 - std::exp(-dt / (high > _high ? 0.035f : 0.12f)));
    if (!live || _low < 0.005f) _low = 0;
    if (!live || _high < 0.005f) _high = 0;
    for (size_t i = 0; i < _count;) {
        auto& p = _pool[i];
        p.height += p.velocity * dt - 0.5f * gravity * dt * dt;
        p.velocity -= gravity * dt;
        p.x += static_cast<int>(((p.seed & 15) - 7) * 32.0f * dt);
        if (p.height < 0) { p = _pool[--_count]; continue; }
        ++i;
    }
    const float lowRate = 16000 * _low, highRate = 6000 * _high;
    const float rate = 1400 + lowRate + highRate;
    _emission += rate * dt;
    const int births = static_cast<int>(_emission);
    _emission -= births;
    for (int i = 0; i < births && _count < capacity; ++i) {
        const float choice = random() * rate;
        spawn(choice < 1400 ? 0 : choice < 1400 + lowRate ? 1 : 2,
              choice < 1400 + lowRate ? _low : _high);
    }
    std::memset(_density, 0, 320 * sceneHeight);
    _visible = 0;
    for (size_t i = 0; i < _count; ++i) {
        const auto& p = _pool[i];
        const int x = 168 + p.x / 64, y = static_cast<int>(baseY + p.z / 64.0f - p.height);
        if (x < 0 || x >= 320 || y < 0 || y >= sceneHeight) continue;
        ++_visible;
        auto& density = _density[y * 320 + x];
        density = std::min<unsigned>(31, density + 2 + ((p.seed >> 8) & 3));
        if (!(p.seed & 31) && y + 1 < sceneHeight) {
            auto& tail = _density[(y + 1) * 320 + x];
            tail = std::min<unsigned>(31, tail + 2);
        }
    }
    std::fill_n(pixels, 320 * 240, pixel(background));
    ring(pixels, false);
    for (int y = 0; y < sceneHeight; ++y) {
        const auto* colors = _palette + y * shades;
        for (int x = 0; x < 320; ++x) {
            const unsigned density = _density[y * 320 + x];
            if (density) pixels[y * 320 + x] = colors[density];
        }
    }
    ring(pixels, true);
    type::draw(canvas, "SPARKS", 5, 202, labelColor, background);
    pairLabel(canvas, "SIDES", "LOWS", 80);
    pairLabel(canvas, "MIDDLE", "HIGHS", 199);
    char number[16];
    std::snprintf(number, sizeof(number), "%u", static_cast<unsigned>(_visible));
    type::draw(canvas, number, 5, 216, valueColor, background, type::Style::Value);
    std::snprintf(number, sizeof(number), "%u %%", static_cast<unsigned>(lowPercent()));
    type::draw(canvas, number, 80, 216, valueColor, background, type::Style::Value);
    std::snprintf(number, sizeof(number), "%u %%", static_cast<unsigned>(highPercent()));
    type::draw(canvas, number, 199, 216, valueColor, background, type::Style::Value);
}
} // namespace audio_meter::view
