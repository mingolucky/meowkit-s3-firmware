#pragma once
#include "vu_meter_assets.h"
#include "vu_meter_compositor.h"
#include <LovyanGFX.hpp>
#include <esp32-hal-psram.h>
#include <cstdlib>

namespace audio_meter::view {
// Relative microphone VU reference, in dBFS; this is not an SPL calibration.
inline constexpr float kAnalogZeroDb = -30.0f;

inline float analogVuAngle(float level) {
    const float db = -60.0f + 60.0f * std::clamp(level, 0.0f, 1.0f) - kAnalogZeroDb;
    // Measured major ticks on the supplied face, clockwise from vertical.
    constexpr float ticks[] = {-20, -10, -7, -5, -3, 0, 3};
    constexpr float angles[] = {-43.1f, -30.9f, -18.4f, -5.6f, 7.9f, 20.9f, 43.1f};
    if (db <= ticks[0]) return angles[0];
    for (size_t i = 1; i < sizeof(ticks) / sizeof(ticks[0]); ++i) {
        if (db <= ticks[i]) {
            const float t = (db - ticks[i - 1]) / (ticks[i] - ticks[i - 1]);
            return angles[i - 1] + t * (angles[i] - angles[i - 1]);
        }
    }
    return angles[6];
}

class AnalogVu {
public:
    AnalogVu() = default;
    AnalogVu(const AnalogVu&) = delete;
    AnalogVu& operator=(const AnalogVu&) = delete;
    ~AnalogVu() { end(); }

    bool begin() {
        end();
        _background.setPsram(true);
        _background.setColorDepth(16);
        _pixels = static_cast<uint32_t*>(ps_malloc((needlePixels + maskPixels) * sizeof(uint32_t)));
        if (!_pixels || !_background.createSprite(320, 240)
            || !_background.drawPng(vu_meter_bg_png, vu_meter_bg_png_len)
            || !vu_meter::decode(vu_meter_needle_png, vu_meter_needle_png_len, vu_meter::needleRect, _pixels)
            || !vu_meter::decode(vu_meter_mask_png, vu_meter_mask_png_len, vu_meter::maskRect, _pixels + needlePixels)) {
            end();
            return false;
        }
        // Remove the white matte outside the bezel's rounded corners once.
        _background.fillTriangle(0, 0, 4, 0, 0, 4, 0x000000u);
        _background.fillTriangle(319, 0, 315, 0, 319, 4, 0x000000u);
        _background.fillTriangle(0, 239, 3, 239, 0, 236, 0x000000u);
        _background.fillTriangle(319, 239, 316, 239, 319, 236, 0x000000u);
        return true;
    }
    void end() {
        _background.deleteSprite();
        std::free(_pixels);
        _pixels = nullptr;
    }
    void draw(LGFX_Sprite& canvas, float level) const {
        auto* frame = static_cast<uint16_t*>(canvas.getBuffer());
        std::memcpy(frame, _background.getBuffer(), 320 * 240 * sizeof(uint16_t));
        vu_meter::compositeNeedle(frame, _pixels, analogVuAngle(level));
        vu_meter::compositeMask(frame, _pixels + needlePixels);
    }

private:
    static constexpr size_t needlePixels = vu_meter::needleRect.w * vu_meter::needleRect.h;
    static constexpr size_t maskPixels = vu_meter::maskRect.w * vu_meter::maskRect.h;
    LGFX_Sprite _background;
    uint32_t* _pixels = nullptr;
};
} // namespace audio_meter::view
