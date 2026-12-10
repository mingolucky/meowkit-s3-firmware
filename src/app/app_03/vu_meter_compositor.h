#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <lgfx/utility/lgfx_pngle.h>

namespace vu_meter {
struct Rect { int x, y, w, h; };
constexpr Rect needleRect {151, 101, 104, 128};
constexpr Rect maskRect {140, 219, 42, 14};
constexpr Rect movingArea {40, 68, 240, 165};
constexpr float pivotX = 160.0f, pivotY = 240.0f;
// The supplied shaft and hub have different source centers.
constexpr float sourcePivotX = 156.5f, sourcePivotY = 240.0f;
constexpr float sourceAngle = 34.9f;
constexpr int maskOffsetX = -2; // Source hub center x=162 -> shared pivot x=160.

// Keep only each overlay's occupied rectangle, in premultiplied ARGB.
struct Decode {
    const uint8_t* png;
    size_t size, position;
    Rect rect;
    uint32_t* pixels;
};
inline uint32_t readPng(void* data, uint8_t* dst, uint32_t len) {
    auto& d = *static_cast<Decode*>(data);
    len = std::min<size_t>(len, d.size - d.position);
    if (dst) std::memcpy(dst, d.png + d.position, len);
    d.position += len;
    return len;
}
inline void storePixels(void* data, uint32_t x, uint32_t y,
                        uint_fast8_t step, size_t len, const uint8_t* argb) {
    auto& d = *static_cast<Decode*>(data);
    const auto& r = d.rect;
    if (y < r.y || y >= r.y + r.h) return;
    for (size_t i = 0; i < len; ++i, x += step, argb += 4) {
        if (x < r.x || x >= r.x + r.w) continue;
        const unsigned a = argb[0];
        d.pixels[(y - r.y) * r.w + x - r.x] = (a << 24)
            | ((argb[1] * a + 127) / 255 << 16)
            | ((argb[2] * a + 127) / 255 << 8)
            | (argb[3] * a + 127) / 255;
    }
}
inline bool decode(const uint8_t* png, size_t size, Rect rect, uint32_t* pixels) {
    std::memset(pixels, 0, rect.w * rect.h * sizeof(uint32_t));
    Decode data {png, size, 0, rect, pixels};
    auto* decoder = lgfx_pngle_new();
    if (!decoder) return false;
    const bool ok = lgfx_pngle_prepare(decoder, readPng, &data) >= 0
        && lgfx_pngle_get_width(decoder) == 320 && lgfx_pngle_get_height(decoder) == 240
        && lgfx_pngle_decomp(decoder, storePixels) >= 0;
    lgfx_pngle_destroy(decoder);
    return ok;
}

// LGFX 16-bit sprite buffers contain byte-swapped RGB565.
inline uint16_t blend(uint16_t swapped, uint32_t argb) {
    const unsigned a = argb >> 24;
    if (!a) return swapped;
    const uint16_t rgb = (swapped >> 8) | (swapped << 8);
    const unsigned inv = 255 - a;
    const unsigned r = ((argb >> 16) & 255) + ((rgb >> 11) * 255 / 31 * inv + 127) / 255;
    const unsigned g = ((argb >> 8) & 255) + (((rgb >> 5) & 63) * 255 / 63 * inv + 127) / 255;
    const unsigned b = (argb & 255) + ((rgb & 31) * 255 / 31 * inv + 127) / 255;
    const uint16_t out = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    return (out >> 8) | (out << 8);
}
inline uint32_t interpolate(uint32_t a, uint32_t b, unsigned t) {
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const unsigned value = (((a >> shift) & 255) * (256 - t)
                              + ((b >> shift) & 255) * t + 128) >> 8;
        out |= value << shift;
    }
    return out;
}
inline uint32_t sample(const uint32_t* pixels, float x, float y) {
    const int ix = std::floor(x), iy = std::floor(y);
    const unsigned fx = (x - ix) * 256, fy = (y - iy) * 256;
    auto at = [&](int px, int py) -> uint32_t {
        return px >= 0 && px < needleRect.w && py >= 0 && py < needleRect.h
            ? pixels[py * needleRect.w + px] : 0;
    };
    return interpolate(interpolate(at(ix, iy), at(ix + 1, iy), fx),
                       interpolate(at(ix, iy + 1), at(ix + 1, iy + 1), fx), fy);
}
inline void compositeNeedle(uint16_t* frame, const uint32_t* pixels, float angle) {
    const float radians = (angle - sourceAngle) * 0.01745329252f;
    const float co = std::cos(radians), si = std::sin(radians);
    float left = 320, top = 240, right = 0, bottom = 0;
    for (int y : {needleRect.y - 1, needleRect.y + needleRect.h}) {
        for (int x : {needleRect.x - 1, needleRect.x + needleRect.w}) {
            const float dx = x - sourcePivotX, dy = y - sourcePivotY;
            const float px = pivotX + dx * co - dy * si;
            const float py = pivotY + dx * si + dy * co;
            left = std::min(left, px); right = std::max(right, px);
            top = std::min(top, py); bottom = std::max(bottom, py);
        }
    }
    const int x0 = std::max(movingArea.x, static_cast<int>(std::floor(left)));
    const int y0 = std::max(movingArea.y, static_cast<int>(std::floor(top)));
    const int x1 = std::min(movingArea.x + movingArea.w, static_cast<int>(std::ceil(right)) + 1);
    // The pivot lies below the glass; keep the needle off the lower bezel.
    const int y1 = std::min(movingArea.y + movingArea.h, static_cast<int>(std::ceil(bottom)) + 1);
    for (int y = y0; y < y1; ++y) {
        float sx = sourcePivotX + (x0 - pivotX) * co + (y - pivotY) * si - needleRect.x;
        float sy = sourcePivotY - (x0 - pivotX) * si + (y - pivotY) * co - needleRect.y;
        for (int x = x0; x < x1; ++x, sx += co, sy -= si) {
            auto& dst = frame[y * 320 + x];
            dst = blend(dst, sample(pixels, sx, sy));
        }
    }
}
inline void compositeMask(uint16_t* frame, const uint32_t* pixels) {
    for (int y = 0; y < maskRect.h; ++y) {
        for (int x = 0; x < maskRect.w; ++x) {
            auto& dst = frame[(y + maskRect.y) * 320 + x + maskRect.x + maskOffsetX];
            dst = blend(dst, pixels[y * maskRect.w + x]);
        }
    }
}
} // namespace vu_meter
