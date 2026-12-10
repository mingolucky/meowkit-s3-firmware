#pragma once
#include "audio_meter_dsp.h"
#include "audio_meter_readout.h"
#include "audio_meter_type.h"
#include "audio_meter_analog_vu.h"
#include <cstdio>

// One instrument per screen, using the reference video's quiet grey frame,
// tracked typography, black traces and a single restrained blue accent.
namespace audio_meter::view {
constexpr uint32_t paper = 0xE4E5E8u;
constexpr uint32_t ink = 0x1D1E23u;
constexpr uint32_t muted = 0x7E7D80u;
constexpr uint32_t border = 0xB0B0B3u;
constexpr uint32_t grid = 0xD4D5D8u;
constexpr uint32_t ghost = 0xB9BBC0u;
constexpr uint32_t accent = 0x326CC1u;
constexpr uint32_t rawTrace = 0x858B94u;
constexpr uint32_t minorGrid = 0xDCDDE0u;
constexpr uint32_t flowTrail[] = {0xCCD4E1u, 0x9DB4D7u, 0x6F91C8u};
constexpr float pi = 3.14159265359f;
// These rectangles also define the LCD's partial transfers.
constexpr int plotX = 18, plotY = 14, plotW = 284, plotH = 166;
constexpr int metricsX = 18, metricsY = 188, metricsW = 284, metricsH = 50;
constexpr int scopeWidth = 280;
constexpr int vectorX = plotX + plotW / 2;
constexpr int vectorY = plotY + plotH / 2;
constexpr int vectorRadius = 61;
constexpr size_t scopeWindowSamples = 192; // 12ms at the existing 16kHz input
constexpr int scopeCenter = 113, scopeAmplitude = 59;
constexpr float blueContourScale = 0.76f;
constexpr size_t displayBands = 16;

struct Animation {
    float bars[kSpectrumBands] = {};
    float peaks[kSpectrumBands] = {};
    float needle = 0;
    float peakHold[kSpectrumBands] = {};
    struct Trace {
        int16_t x[kFrameSamples / 2] = {};
        int16_t y[kFrameSamples / 2] = {};
        size_t count = 0;
    } flow[3];
    uint8_t head = 0;
    uint8_t mode = 255;
    void reset(uint8_t nextMode = 255) { *this = Animation{}; mode = nextMode; }
    void advance(const AudioFrame& f, float dt) {
        dt = std::max(0.001f, std::min(0.06f, dt));
        needle += (f.level - needle) * (1 - std::exp(-dt / 0.025f));
        for (size_t i = 0; i < kSpectrumBands; ++i) {
            const float tau = f.spectrum[i] > bars[i] ? 0.018f : 0.055f;
            bars[i] += (f.spectrum[i] - bars[i]) * (1 - std::exp(-dt / tau));
            const float top = std::max(bars[i], f.spectrum[i]);
            if (top >= peaks[i]) {
                peaks[i] = top;
                peakHold[i] = 0.12f;
            } else if (peakHold[i] > 0) {
                peakHold[i] = std::max(0.0f, peakHold[i] - dt);
            } else {
                // A floating peak block slows naturally as it settles onto
                // the current column, instead of falling at a fixed speed.
                peaks[i] += (top - peaks[i]) * (1 - std::exp(-dt / 0.60f));
            }
        }
    }
};

inline float limit(float value, float low, float high) {
    return std::max(low, std::min(high, value));
}
inline float softLimit(float value) {
    const float a = std::fabs(value);
    if (a <= 0.75f) return value;
    const float knee = a - 0.75f;
    return std::copysign(0.75f + 0.25f * knee / (0.25f + knee), value);
}

inline float smoothSample(const float* samples, size_t count, size_t index) {
    if (!count) return 0;
    float value = 0;
    constexpr float weights[] = {1, 2, 3, 4, 5, 4, 3, 2, 1};
    for (int tap = -4; tap <= 4; ++tap) {
        const int sample = std::max(0, std::min(static_cast<int>(count) - 1,
                                              static_cast<int>(index) + tap));
        value += samples[sample] * weights[tap + 4];
    }
    return value / 25.0f;
}

template<class Canvas>
void caption(Canvas& c, const char* value, int x, int y,
             type::Style style = type::Style::Label, uint32_t color = muted) {
    type::draw(c, value, x, y, color, paper, style);
}

template<class Canvas>
void scopeGrid(Canvas& c, size_t visibleSamples) {
    const size_t samples = visibleSamples ? visibleSamples : scopeWindowSamples;
    // Half-millisecond subdivisions; strong lines each 1ms. Grid and samples
    // share the same time transform, including short capture blocks.
    for (size_t sample = 8; sample < samples; sample += 8) {
        const int x = 20 + sample * scopeWidth / samples;
        c.drawFastVLine(x, plotY + 1, plotH - 2, sample % 16 ? minorGrid : grid);
    }
    for (int quarter = -4; quarter <= 4; ++quarter) {
        const int y = scopeCenter - quarter * scopeAmplitude / 4;
        c.drawFastHLine(20, y, scopeWidth, quarter == 0 ? border : quarter % 2 ? minorGrid : grid);
    }
}

struct SpectrumColumn { int x, width, center; };
inline SpectrumColumn spectrumColumn(size_t index) {
    const int cellX = 20 + index * scopeWidth / displayBands;
    const int cellW = (index + 1) * scopeWidth / displayBands - index * scopeWidth / displayBands;
    const int width = cellW * 4 / 7;
    const int x = cellX + (cellW - width) / 2;
    return {x, width, x + width / 2};
}
template<class Canvas>
void spectrumGrid(Canvas& c) {
    for (size_t i = 0; i < displayBands; ++i)
        c.drawFastVLine(spectrumColumn(i).center, plotY + 1, plotH - 2, grid);
    // Same normalized height transform as the columns, with eighth-scale
    // subdivisions and quarter-scale major energy lines.
    for (int eighth = 0; eighth <= 8; ++eighth)
        c.drawFastHLine(20, 178 - eighth * 123 / 8, scopeWidth, eighth % 2 ? minorGrid : grid);
}

template<class Canvas>
void scope(Canvas& c, const AudioFrame& f) {
    size_t start = 0;
    const float* trigger = f.rmsDb[0] >= f.rmsDb[1] ? f.left : f.right;
    for (size_t i = 1; i < f.sampleCount / 4; ++i) {
        if (trigger[i - 1] <= 0 && trigger[i] > 0) { start = i; break; }
    }
    const size_t count = f.sampleCount > start ? std::min(scopeWindowSamples, f.sampleCount - start) : 0;
    scopeGrid(c, count);
    // Two views of one synchronous signal: a fast grey outline and a smooth
    // blue contour. The louder input avoids a flat view if one mic is quiet.
    for (int layer = 0; layer < 2; ++layer) {
        int previousY = scopeCenter;
        for (int x = 0; x < scopeWidth; ++x) {
            const size_t i = start + (count ? x * count / scopeWidth : 0);
            const float sample = count ? (layer ? smoothSample(trigger, f.sampleCount, i) : trigger[i]) : 0;
            // A full-size grey outer contour and a quieter blue inner contour
            // remain distinguishable even for low-frequency mono material.
            const int y = scopeCenter - softLimit(sample * f.displayGain) * scopeAmplitude
                                      * (layer ? blueContourScale : 1.0f);
            if (x) {
                c.drawLine(19 + x, previousY, 20 + x, y, layer ? accent : rawTrace);
                if (layer) c.drawLine(19 + x, previousY - 1, 20 + x, y - 1, accent);
            }
            previousY = y;
        }
    }
}

template<class Canvas>
void spectrum(Canvas& c, const AudioFrame& f, const Animation* animation = nullptr) {
    spectrumGrid(c);
    const float* bands = animation ? animation->bars : f.spectrum;
    const float* peaks = animation ? animation->peaks : f.spectrumPeak;
    float columns[displayBands] = {}, holds[displayBands] = {};
    size_t active = 0;
    for (size_t i = 0; i < displayBands; ++i) {
        // Rebin the 24 logarithmic FFT bands into the reference's 16 columns.
        // Adjacent-band maxima retain narrow peaks and anti-phase stereo energy.
        for (size_t j = i * kSpectrumBands / displayBands;
             j < (i + 1) * kSpectrumBands / displayBands; ++j) {
            columns[i] = std::max(columns[i], bands[j]);
            holds[i] = std::max(holds[i], peaks[j]);
        }
        if (columns[i] > columns[active]) active = i;
    }
    for (size_t i = 0; i < displayBands; ++i) {
        const auto column = spectrumColumn(i);
        const int x = column.x, width = column.width;
        const int h = limit(columns[i], 0, 1) * 123;
        if (h > 0) c.fillRect(x, 178 - h, width, h, i == active ? accent : ink);
        if (holds[i] > 0.01f) {
            const int y = 174 - limit(holds[i], 0, 1) * 123;
            // A floating cap spans the whole column, with aligned edges.
            c.fillRect(x, y - 1, width, 3, accent);
        }
    }
}

inline void vectorPoint(const AudioFrame& f, size_t i, int& x, int& y, bool smooth = false) {
    const float left = smooth ? smoothSample(f.left, f.sampleCount, i) : f.left[i];
    const float right = smooth ? smoothSample(f.right, f.sampleCount, i) : f.right[i];
    float mid = (left + right) * 0.5f * f.displayGain;
    float side = (right - left) * 0.5f * f.displayGain;
    const float length = std::sqrt(mid * mid + side * side);
    if (length > 0.75f) {
        const float scale = softLimit(length) / length;
        mid *= scale; side *= scale;
    }
    // Uniform radial scaling separates the two contours without inventing
    // channel differences: mono stays vertical and anti-phase stays horizontal.
    const float scale = smooth ? blueContourScale : 1.0f;
    x = vectorX + side * vectorRadius * scale;
    y = vectorY - mid * vectorRadius * scale;
}

template<class Canvas>
void vector(Canvas& c, const AudioFrame& f, Animation* animation = nullptr) {
    constexpr int cx = vectorX, cy = vectorY, r = vectorRadius;
    c.drawCircle(cx, cy, r, grid);
    c.drawCircle(cx, cy, r / 2, grid);
    c.drawFastHLine(cx - r, cy, 2 * r + 1, grid);
    c.drawFastVLine(cx, cy - r, 2 * r + 1, grid);
    c.drawLine(cx - 43, cy - 43, cx + 43, cy + 43, border);
    c.drawLine(cx - 43, cy + 43, cx + 43, cy - 43, border);
    if (animation && f.displayGain > 0.1f) {
        for (int age = 2; age >= 0; --age) {
            const auto& trace = animation->flow[(animation->head + 2 - age) % 3];
            for (size_t i = 1; i < trace.count; ++i)
                c.drawLine(trace.x[i - 1], trace.y[i - 1], trace.x[i], trace.y[i], flowTrail[2 - age]);
        }
    }
    int previousX = cx, previousY = cy;
    for (size_t i = 0; i < f.sampleCount; ++i) {
        int x, y; vectorPoint(f, i, x, y);
        if (i) c.drawLine(previousX, previousY, x, y, rawTrace);
        previousX = x; previousY = y;
    }
    previousX = cx; previousY = cy;
    for (size_t i = 0; i < f.sampleCount; ++i) {
        int x, y; vectorPoint(f, i, x, y, true);
        if (i) {
            c.drawLine(previousX, previousY, x, y, accent);
            if (std::abs(x - previousX) > std::abs(y - previousY))
                c.drawLine(previousX, previousY + 1, x, y + 1, accent);
            else c.drawLine(previousX + 1, previousY, x + 1, y, accent);
        }
        previousX = x; previousY = y;
    }
    if (animation) {
        auto& trace = animation->flow[animation->head];
        trace.count = (f.sampleCount + 1) / 2;
        for (size_t i = 0; i < trace.count; ++i) {
            int x, y; vectorPoint(f, i * 2, x, y, true);
            trace.x[i] = x; trace.y[i] = y;
        }
        animation->head = (animation->head + 1) % 3;
    }
    c.fillCircle(previousX, previousY, 1, accent);
}

inline float combinedRms(const float* rms) {
    const float power = 0.5f * (std::pow(10.0f, rms[0] * 0.1f) + std::pow(10.0f, rms[1] * 0.1f));
    return std::max(kSilenceDb, 10.0f * std::log10(std::max(power, 1e-12f)));
}

template<class Canvas>
void render(Canvas& c, uint8_t mode, const AudioFrame& f, bool live, const AnalogVu& dial,
            Animation* animation = nullptr, float dt = 0.02f,
            const Readouts* readouts = nullptr) {
    mode %= 4;
    if (animation) {
        if (animation->mode != mode || !live) animation->reset(mode);
        animation->advance(f, dt);
    }
    if (mode == 0) {
        dial.draw(c, live ? (animation ? animation->needle : f.level) : 0.0f);
        return;
    }
    c.fillScreen(paper);
    switch (mode) {
        case 1: scope(c, f); break;
        case 2: spectrum(c, f, animation); break;
        case 3: vector(c, f, animation); break;
    }
    c.drawRect(plotX, plotY, plotW, plotH, border);
    const char* titles[] = {"VU METER", "SCOPE", "SPECTRUM", "VECTOR"};
    caption(c, titles[mode], 34, 28, type::Style::Title);
    const char* labels[] = {"LEVEL", "MOMENTARY", "INTEGRATED", "PEAK"};
    caption(c, labels[mode], 20, 192);
    bool valid = readouts ? readouts->valid : live;
    float value = mode == 3
        ? (readouts ? readouts->peakDb : std::max(f.peakDb[0], f.peakDb[1]))
        : combinedRms(readouts ? readouts->rmsDb : f.rmsDb);
    if (mode == 1) {
        valid = live && (readouts ? readouts->momentaryValid : f.momentaryValid);
        value = readouts ? readouts->momentaryLufs : f.momentaryLufs;
    } else if (mode == 2) {
        valid = live && (readouts ? readouts->integratedValid : f.integratedValid);
        value = readouts ? readouts->integratedLufs : f.integratedLufs;
    }
    const char* unit = mode == 1 || mode == 2 ? "LUFS" : "dBFS";
    char number[24];
    if (valid) std::snprintf(number, sizeof(number), "%.1f %s", value, unit);
    else std::snprintf(number, sizeof(number), "-- %s", unit);
    caption(c, number, 20, 208, type::Style::Value, ink);
    if (!live) caption(c, "NO INPUT", 252, 193, type::Style::Small);
}
}
