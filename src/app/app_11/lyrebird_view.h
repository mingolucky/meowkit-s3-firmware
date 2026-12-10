// Compact, dark native-player presentation for the MK 320 x 240 display.
#pragma once
#include "lyrebird_type.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>

namespace meow_lyrebird::view {
constexpr int PlotX = 8, PlotY = 49, PlotW = 304, PlotH = 146;
constexpr std::uint32_t Background = 0x000000, Text = 0xF5F5F7;
constexpr std::uint32_t Secondary = 0x8E8E93, Surface = 0x202024;
constexpr std::uint32_t Blue = 0x0A84FF;
struct Screen {
    const char* name = "All Birds";
    std::uint32_t now = 0, nameSince = 0;
    int slot = 0, total = 2424, volume = 55, roster = 24;
    bool paused = false, solo = false, volumeHUD = false;
    float aPress = 0, bPress = 0, volumePosition = 55;
};
inline std::uint32_t mix(std::uint32_t a, std::uint32_t b, float amount) {
    const unsigned t = unsigned(std::max(0.0f, std::min(1.0f, amount)) * 255 + 0.5f);
    const unsigned inverse = 255 - t;
    const auto channel = [&](int shift) {
        return ((((a >> shift) & 255) * inverse + ((b >> shift) & 255) * t + 127) / 255) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}
template<class Canvas>
struct TitleCanvas {
    Canvas& canvas;
    bool fadeLeft, fadeRight;
    void fillRect(int x, int y, int w, int h, std::uint32_t color) {
        if ((!fadeLeft || x >= 22) && (!fadeRight || x + w <= 298)) {
            canvas.fillRect(x, y, w, h, color); return;
        }
        for (int column = std::max(14, x); column < std::min(306, x + w); ++column) {
            float opacity = 1;
            if (fadeLeft) opacity = std::min(opacity, (column - 13.5f) / 8.0f);
            if (fadeRight) opacity = std::min(opacity, (305.5f - column) / 8.0f);
            canvas.fillRect(column, y, 1, h, mix(Background, color, opacity));
        }
    }
};

// Scanline corner coverage keeps tiny controls smooth without a bitmap asset.
template<class Canvas>
void rounded(Canvas& c, int x, int y, int w, int h, float radius,
             std::uint32_t color, std::uint32_t behind = Background) {
    if (w <= 0 || h <= 0) return;
    radius = std::max(0.0f, std::min(radius, 0.5f * std::min(w, h)));
    for (int row = 0; row < h; ++row) {
        const float fy = row + 0.5f;
        const float dy = fy < radius ? radius - fy : fy > h - radius ? fy - (h - radius) : 0;
        const float inset = dy > 0 ? radius - std::sqrt(std::max(0.0f, radius * radius - dy * dy)) : 0;
        const float left = x + inset, right = x + w - inset;
        const int first = int(std::floor(left)), last = int(std::ceil(right)) - 1;
        if (last <= first) continue;
        if (last > first + 1) c.fillRect(first + 1, y + row, last - first - 1, 1, color);
        c.fillRect(first, y + row, 1, 1, mix(behind, color, first + 1 - left));
        c.fillRect(last, y + row, 1, 1, mix(behind, color, right - last));
    }
}
template<class Canvas>
void speaker(Canvas& c, int x, int y, std::uint32_t color, bool silent) {
    c.fillRect(x, y + 4, 3, 5, color);
    for (int n = 0; n < 4; ++n) c.fillRect(x + 3 + n, y + 3 - n, 1, 7 + n * 2, color);
    if (silent) {
        c.drawLine(x + 10, y + 4, x + 14, y + 8, color);
        c.drawLine(x + 14, y + 4, x + 10, y + 8, color);
    } else {
        c.drawLine(x + 9, y + 3, x + 11, y + 5, color);
        c.drawLine(x + 11, y + 5, x + 11, y + 7, color);
        c.drawLine(x + 11, y + 7, x + 9, y + 9, color);
        c.drawLine(x + 12, y + 1, x + 15, y + 4, color);
        c.drawLine(x + 15, y + 4, x + 15, y + 8, color);
        c.drawLine(x + 15, y + 8, x + 12, y + 11, color);
    }
}
template<class Canvas>
void transport(Canvas& c, int x, int y, bool paused, std::uint32_t color,
               std::uint32_t behind) {
    if (paused) {
        for (int n = 0; n < 9; ++n) {
            const int half = (8 - n) / 2;
            c.fillRect(x + n, y + 5 - half, 1, half * 2 + 1, color);
        }
    } else {
        rounded(c, x, y, 3, 11, 1.3f, color, behind);
        rounded(c, x + 6, y, 3, 11, 1.3f, color, behind);
    }
}
template<class Canvas>
void key(Canvas& c, const char* label, int x, std::uint32_t surface, bool primary) {
    const auto tint = primary ? mix(surface, 0xFFFFFF, 0.17f) : 0x39383C;
    rounded(c, x, 202, 17, 17, 5, tint, surface);
    type::draw(c, label, x + (17 - type::width(label, type::Style::Caption)) / 2,
               205, Text, tint, type::Style::Caption);
}
template<class Canvas>
void draw(Canvas& c, const Screen& s) {
    using type::Style;
    const char* name = s.slot == 0 ? "All Birds" : s.name;
    const int width = type::width(name, Style::Title);
    int offset = 0;
    if (width > 292) {
        const std::uint32_t travel = std::uint32_t(width - 292) * 30;
        const auto phase = (s.now - s.nameSince) % (travel + 2800);
        if (phase > 1400) offset = std::min(width - 292, int((phase - 1400) / 30));
    }
    c.setClipRect(14, 6, 292, 27);
    TitleCanvas<Canvas> title{c, offset > 0, width - offset > 292};
    type::draw(title, name, 14 - offset, 8, Text, Background, Style::Title);
    c.clearClipRect();

    const char* mode = s.paused ? "Paused" : s.solo ? "Solo" : "Chorus";
    const float breath = 0.72f + 0.28f * std::sin(s.now * 0.003141593f);
    rounded(c, 14, 38, 5, 5, 2.5f, s.paused ? Secondary : mix(0x174C7C, Blue, breath));
    type::draw(c, mode, 24, 34, s.paused ? Secondary : 0x64B5FF, Background, Style::Caption);
    char label[40];
    std::snprintf(label, sizeof(label), "%d / %d", s.slot + 1, s.total);
    type::draw(c, label, 84, 34, Secondary, Background, Style::Caption);
    speaker(c, 250, 33, Secondary, s.volume == 0);
    std::snprintf(label, sizeof(label), "%d%%", s.volume);
    type::draw(c, label, 306 - type::width(label, Style::Caption), 34,
               0xD1D1D6, Background, Style::Caption);

    const auto secondaryFill = mix(Surface, 0x3A3A3C, s.aPress);
    const auto primaryFill = mix(Blue, 0x5EACFF, s.bPress);
    rounded(c, 12, 197, 142, 27, 13.5f, secondaryFill);
    rounded(c, 166, 197, 142, 27, 13.5f, primaryFill);
    key(c, "A", 24, secondaryFill, false);
    key(c, "B", 178, primaryFill, true);
    type::draw(c, "Mode", 72, 204, Text, secondaryFill, Style::Body);
    transport(c, 215, 205, s.paused, Text, primaryFill);
    type::draw(c, s.paused ? "Play" : "Pause", 235, 204, Text, primaryFill, Style::Body);
    type::draw(c, "< > Bird   ^ v Vol", 14, 228, Secondary, Background, Style::Caption);
    const char* hold = "Hold A All / B Exit";
    type::draw(c, hold, 306 - type::width(hold, Style::Caption), 228,
               Secondary, Background, Style::Caption);

    if (s.volumeHUD) {
        constexpr std::uint32_t hud = 0x303034, track = 0x545458;
        rounded(c, 94, 162, 132, 27, 13.5f, hud);
        speaker(c, 105, 169, 0xE5E5EA, s.volume == 0);
        rounded(c, 131, 174, 53, 3, 1.5f, track, hud);
        const float amount = std::max(0.0f, std::min(100.0f, s.volumePosition));
        const int fill = int(53 * amount / 100.0f + 0.5f);
        if (fill > 1) rounded(c, 131, 174, fill, 3, 1.5f, Text, hud);
        rounded(c, 128 + int(53 * amount / 100.0f), 172, 7, 7, 3.5f, Text, hud);
        std::snprintf(label, sizeof(label), "%d", s.volume);
        type::draw(c, label, 215 - type::width(label, Style::Caption), 169,
                   Text, hud, Style::Caption);
    }
}
} // namespace meow_lyrebird::view
