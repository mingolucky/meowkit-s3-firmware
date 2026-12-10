#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

// Stereo loudness of the *captured digital PCM*, before display gain.
// Definitions: ITU-R BS.1770-5 Annex 1; EBU Tech 3341 (2023), sections 2.2/2.3.
// https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf
// https://tech.ebu.ch/files/live/sites/tech/files/shared/tech/tech3341.pdf
namespace audio_meter {
namespace loudness_detail {
struct Coefficients { double b0, b1, b2, a1, a2; };

// Bilinear K-weighting parameterization. At 48k these reproduce the ITU
// tables; the same sample-rate transform is used by libebur128's reference
// implementation. Two biquads avoid an ill-conditioned fourth-order filter.
// https://github.com/jiixyj/libebur128/blob/master/ebur128/ebur128.c
inline Coefficients shelf(double rate) {
    constexpr double pi = 3.14159265358979323846;
    const double k = std::tan(pi * 1681.974450955533 / rate);
    const double q = 0.7071752369554196;
    const double high = std::pow(10.0, 3.999843853973347 / 20.0);
    const double middle = std::pow(high, 0.4996667741545416);
    const double denominator = 1.0 + k / q + k * k;
    return {(high + middle * k / q + k * k) / denominator,
            2.0 * (k * k - high) / denominator,
            (high - middle * k / q + k * k) / denominator,
            2.0 * (k * k - 1.0) / denominator,
            (1.0 - k / q + k * k) / denominator};
}
inline Coefficients highPass(double rate) {
    constexpr double pi = 3.14159265358979323846;
    const double k = std::tan(pi * 38.13547087602444 / rate);
    const double q = 0.5003270373238773;
    const double denominator = 1.0 + k / q + k * k;
    return {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / denominator,
            (1.0 - k / q + k * k) / denominator};
}
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;
    void configure(const Coefficients& c) {
        b0 = c.b0; b1 = c.b1; b2 = c.b2; a1 = c.a1; a2 = c.a2;
        clear();
    }
    void clear() { z1 = z2 = 0; }
    float process(float sample) {
        const float output = b0 * sample + z1;
        z1 = b1 * sample - a1 * output + z2;
        z2 = b2 * sample - a2 * output;
        return output;
    }
    void flushTinyState() {
        if (std::fabs(z1) < 1e-20f) z1 = 0;
        if (std::fabs(z2) < 1e-20f) z2 = 0;
    }
};
} // namespace loudness_detail

class Loudness {
public:
    static constexpr unsigned kRate = 16000;
    static constexpr unsigned kHopSamples = kRate / 10;
    static constexpr unsigned kWindowHops = 4;
    static constexpr size_t kHistogramBins = 1000;

    Loudness() {
        const auto shelf = loudness_detail::shelf(kRate);
        const auto highPass = loudness_detail::highPass(kRate);
        for (unsigned channel = 0; channel < 2; ++channel) {
            _shelf[channel].configure(shelf);
            _highPass[channel].configure(highPass);
        }
        reset();
    }
    void reset() {
        // Do not assign a temporary Loudness here: its fixed histogram is
        // deliberately larger than the embedded capture task's stack.
        for (unsigned channel = 0; channel < 2; ++channel) {
            _shelf[channel].clear(); _highPass[channel].clear();
        }
        std::fill(_chunks, _chunks + kWindowHops, 0.0);
        std::fill(_histogramPower, _histogramPower + kHistogramBins, 0.0);
        std::fill(_histogramCount, _histogramCount + kHistogramBins, uint64_t(0));
        _chunkIndex = _completedChunks = _chunkFrames = 0;
        _chunkEnergy = 0;
        _absolutePower = 0;
        _absoluteCount = 0;
        _momentary = _integrated = noLoudness();
    }

    // All frames are consumed, even if a call crosses several 100ms boundaries.
    // Stereo weights are both one: powers are summed, not averaged or downmixed.
    void process(const int16_t* interleaved, size_t frames) {
        if (!interleaved) return;
        for (size_t i = 0; i < frames; ++i) {
            float energy = 0;
            for (unsigned channel = 0; channel < 2; ++channel) {
                const float input = interleaved[2 * i + channel] / 32768.0f;
                const float weighted = _highPass[channel].process(_shelf[channel].process(input));
                energy += weighted * weighted;
            }
            _chunkEnergy += energy;
            if (++_chunkFrames == kHopSamples) finishChunk();
        }
    }
    float momentaryLufs() const { return _momentary; }
    float integratedLufs() const { return _integrated; }
    bool momentaryValid() const { return std::isfinite(_momentary); }
    bool integratedValid() const { return std::isfinite(_integrated); }

private:
    loudness_detail::Biquad _shelf[2], _highPass[2];
    double _chunks[kWindowHops] = {};
    double _histogramPower[kHistogramBins] = {};
    uint64_t _histogramCount[kHistogramBins] = {};
    double _absolutePower = 0;
    uint64_t _absoluteCount = 0;
    unsigned _chunkIndex = 0, _completedChunks = 0, _chunkFrames = 0;
    float _chunkEnergy = 0;
    float _momentary = noLoudness(), _integrated = noLoudness();

    static float noLoudness() { return -std::numeric_limits<float>::infinity(); }
    static float toLufs(double power) {
        return power > 1e-20 ? static_cast<float>(-0.691 + 10.0 * std::log10(power)) : noLoudness();
    }
    static double gatePower(double lufs) { return std::pow(10.0, (lufs + 0.691) / 10.0); }

    void finishChunk() {
        _chunks[_chunkIndex] = _chunkEnergy;
        _chunkIndex = (_chunkIndex + 1) % kWindowHops;
        if (_completedChunks < kWindowHops) ++_completedChunks;
        _chunkEnergy = 0; _chunkFrames = 0;
        for (unsigned channel = 0; channel < 2; ++channel) {
            _shelf[channel].flushTinyState(); _highPass[channel].flushTinyState();
        }
        if (_completedChunks < kWindowHops) return;
        double sum = 0;
        for (double chunk : _chunks) sum += chunk;
        const double blockPower = sum / (kWindowHops * kHopSamples);
        _momentary = toLufs(blockPower); // ungated, rectangular 400ms window
        if (blockPower <= gatePower(-70.0)) return;

        const size_t bin = static_cast<size_t>(std::max(0.0, std::min(
            static_cast<double>(kHistogramBins - 1), std::floor((_momentary + 70.0) * 10.0))));
        _histogramPower[bin] += blockPower;
        ++_histogramCount[bin];
        _absolutePower += blockPower;
        ++_absoluteCount;
        const double relativeGate = (_absolutePower / _absoluteCount) * 0.1;
        const double threshold = std::max(gatePower(-70.0), relativeGate);
        double gatedPower = 0;
        uint64_t gatedCount = 0;
        for (size_t i = 0; i < kHistogramBins; ++i) {
            const uint64_t count = _histogramCount[i];
            if (!count) continue;
            // Retain the actual block energy sum, not the bucket midpoint.
            // Only the relative-gate membership of one 0.1 LU boundary bucket
            // is approximate. This bounded implementation is not certification
            // of an EBU Mode meter; adversarial gate-boundary material can differ
            // from an unbounded per-block list despite identical filters/windows.
            if (_histogramPower[i] / count > threshold) {
                gatedPower += _histogramPower[i]; gatedCount += count;
            }
        }
        _integrated = gatedCount ? toLufs(gatedPower / gatedCount) : noLoudness();
    }
};
} // namespace audio_meter
