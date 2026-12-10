#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "audio_meter_loudness.h"

// Hardware-independent analysis of the ES7210's two independent PCM channels.
// Feed contiguous blocks of at most kFrameSamples interleaved [L, R] frames.
// Complete AudioFrame snapshots are published through a length-one queue;
// Processor itself belongs exclusively to the capture task.
namespace audio_meter {

constexpr uint32_t kSampleRate = 16000;
constexpr size_t kFrameSamples = 256;
constexpr size_t kSpectrumBands = 24;
constexpr float kSilenceDb = -96.0f;
constexpr float kVuFloorDb = -60.0f;
constexpr float kVuCeilDb = 0.0f;

struct AudioFrame {
    float left[kFrameSamples] = {};
    float right[kFrameSamples] = {};
    float spectrum[kSpectrumBands] = {};
    float spectrumPeak[kSpectrumBands] = {};
    float rmsDb[2] = {kSilenceDb, kSilenceDb};
    float peakDb[2] = {kSilenceDb, kSilenceDb};
    float vu[2] = {};
    float level = 0.0f;
    float correlation = 0.0f;
    // Effective visual gain, common to both channels and including the soft
    // silence gate. Raw PCM and the dBFS readouts are never scaled by it.
    float displayGain = 0.0f;
    float spectrumGainDb = 18.0f;
    float momentaryLufs = kSilenceDb;
    float integratedLufs = kSilenceDb;
    bool momentaryValid = false;
    bool integratedValid = false;
    size_t sampleCount = 0;
};

class Processor {
public:
    Processor() { reset(); }

    void reset()
    {
        _frame = AudioFrame{};
        _loudness.reset();
        _dc[0] = _dc[1] = 0.0f;
        _vuDrive[0] = _vuDrive[1] = _vuDrive[2] = 0.0f;
        _visualPeak = 0.02f;
        _visualGain = 48.0f;
        _visualGate = 0.0f;
        _windowSum = 0.0f;
        for (size_t i = 0; i < kFrameSamples; ++i) {
            _window[i] = 0.5f - 0.5f * std::cos(kTwoPi * i / (kFrameSamples - 1));
            _windowSum += _window[i];
        }
        for (size_t i = 0; i <= kSpectrumBands; ++i)
            _bandEdges[i] = std::pow(128.0f, static_cast<float>(i) / kSpectrumBands);
        for (size_t i = 0; i < kSpectrumBands; ++i) _peakHold[i] = 0.0f;
    }

    const AudioFrame& process(const int16_t* interleaved, size_t frameCount)
    {
        const size_t count = interleaved ? std::min(frameCount, kFrameSamples) : 0;
        _frame.sampleCount = count;
        // Loudness measures captured PCM, before DC removal or visual AGC.
        _loudness.process(interleaved, count);
        _frame.momentaryLufs = _loudness.momentaryLufs();
        _frame.integratedLufs = _loudness.integratedLufs();
        _frame.momentaryValid = _loudness.momentaryValid();
        _frame.integratedValid = _loudness.integratedValid();
        float energy[2] = {};
        float peak[2] = {};
        float cross = 0.0f;
        for (size_t i = 0; i < kFrameSamples; ++i) {
            float samples[2] = {};
            if (i < count) {
                for (size_t channel = 0; channel < 2; ++channel) {
                    const float input = interleaved[2 * i + channel] / 32768.0f;
                    // Independent 10 Hz DC blockers preserve channel phase.
                    _dc[channel] += (input - _dc[channel]) / 256.0f;
                    samples[channel] = input - _dc[channel];
                    energy[channel] += samples[channel] * samples[channel];
                    peak[channel] = std::max(peak[channel], std::fabs(samples[channel]));
                }
                cross += samples[0] * samples[1];
            }
            _frame.left[i] = clamp(samples[0], -1.0f, 1.0f);
            _frame.right[i] = clamp(samples[1], -1.0f, 1.0f);
        }

        const float dt = static_cast<float>(count ? count : kFrameSamples) / kSampleRate;
        const float divisor = static_cast<float>(count ? count : 1);
        for (size_t channel = 0; channel < 2; ++channel) {
            _frame.rmsDb[channel] = toDb(std::sqrt(energy[channel] / divisor));
            _frame.peakDb[channel] = toDb(peak[channel]);
            const float target = vuTarget(_frame.rmsDb[channel]);
            // Catch musical attacks promptly, then settle rather than snap back.
            // The short second stage removes DMA-block stepping; it must not
            // turn into a second slow envelope on top of the displayed needle.
            _vuDrive[channel] = envelope(_vuDrive[channel], target, dt, 0.028f, 0.17f);
            _frame.vu[channel] = envelope(_frame.vu[channel], _vuDrive[channel], dt, 0.012f, 0.012f);
        }
        const float combinedDb = toDb(std::sqrt((energy[0] + energy[1]) / (2.0f * divisor)));
        _vuDrive[2] = envelope(_vuDrive[2], vuTarget(combinedDb), dt, 0.028f, 0.17f);
        _frame.level = envelope(_frame.level, _vuDrive[2], dt, 0.012f, 0.012f);

        updateVisualGain(dt, std::max(peak[0], peak[1]));

        const float denominator = std::sqrt(energy[0] * energy[1]);
        // Silence or a missing channel has no defined phase relationship.
        _frame.correlation = denominator > 1.0e-9f
            ? clamp(cross / denominator, -1.0f, 1.0f) : 0.0f;

        analyzeSpectrum(dt, count);
        return _frame;
    }

    const AudioFrame& frame() const { return _frame; }

private:
    static constexpr float kTwoPi = 6.2831853071795864769f;
    AudioFrame _frame;
    Loudness _loudness;
    float _dc[2] = {};
    float _window[kFrameSamples] = {};
    float _windowSum = 0.0f;
    float _real[kFrameSamples] = {};
    float _imag[kFrameSamples] = {};
    float _power[kFrameSamples / 2 + 1] = {};
    float _bandEdges[kSpectrumBands + 1] = {};
    float _peakHold[kSpectrumBands] = {};
    float _vuDrive[3] = {};
    float _visualPeak = 0.02f;
    float _visualGain = 48.0f;
    float _visualGate = 0.0f;

    static float clamp(float value, float low, float high)
    {
        return std::max(low, std::min(high, value));
    }

    static float toDb(float amplitude)
    {
        return amplitude > 1.5848932e-5f
            ? clamp(20.0f * std::log10(amplitude), kSilenceDb, 0.0f) : kSilenceDb;
    }

    static float vuTarget(float rmsDb)
    {
        // Twice the former 30 dB span: a musical change no longer swings the
        // needle across most of the dial. Keep the scale in true input dBFS.
        return clamp((rmsDb - kVuFloorDb) / (kVuCeilDb - kVuFloorDb), 0.0f, 1.0f);
    }

    static float envelope(float current, float target, float dt, float attack, float release)
    {
        const float tau = target > current ? attack : release;
        return current + (1.0f - std::exp(-dt / tau)) * (target - current);
    }

    void updateVisualGain(float dt, float peak)
    {
        // A slow programme reference compresses only the *display's* dynamic
        // range. sqrt scaling keeps quiet phrases visibly smaller than loud
        // ones instead of normalizing every block to the same height.
        // A single handling/key transient must not poison the slow reference
        // for seconds. Sustained loud input can still raise it every block.
        const float programmePeak = std::min(peak, std::max(_visualPeak * 2.0f, 0.001f));
        _visualPeak = envelope(_visualPeak, programmePeak, dt, 0.06f, 1.8f);
        const float targetGain = clamp(42.0f * std::sqrt(0.02f / std::max(_visualPeak, 0.0002f)),
                                       1.0f, 64.0f);
        _visualGain = envelope(_visualGain, targetGain, dt, 1.2f, 0.025f);
        // Protect a sudden clap before the programme reference has caught up.
        // Renderer uses a soft knee; this limit leaves transient headroom.
        // Limit only this displayed block, not the AGC's persistent state:
        // the normal music following a clap should immediately remain visible.
        const float safeGain = peak > 0.0001f ? std::min(_visualGain, 2.0f / peak) : _visualGain;

        const float rmsDb = std::max(_frame.rmsDb[0], _frame.rmsDb[1]);
        float gate = clamp((rmsDb + 68.0f) / 12.0f, 0.0f, 1.0f);
        gate = gate * gate * (3.0f - 2.0f * gate);
        _visualGate = envelope(_visualGate, gate, dt, 0.018f, 0.18f);
        _frame.displayGain = safeGain * _visualGate;

        // One shared spectral reference preserves bass/treble differences and
        // channel balance. Boost at low mic levels, retain headroom at high ones.
        const float gainDb = clamp(18.0f + 0.5f * (-34.0f - toDb(_visualPeak)), 0.0f, 24.0f);
        _frame.spectrumGainDb = envelope(_frame.spectrumGainDb, gainDb, dt, 0.8f, 0.03f);
    }

    void fft()
    {
        for (size_t i = 1, reversed = 0; i < kFrameSamples; ++i) {
            size_t bit = kFrameSamples >> 1;
            for (; reversed & bit; bit >>= 1) reversed ^= bit;
            reversed ^= bit;
            if (i < reversed) {
                std::swap(_real[i], _real[reversed]);
                std::swap(_imag[i], _imag[reversed]);
            }
        }
        for (size_t length = 2; length <= kFrameSamples; length <<= 1) {
            const float stepReal = std::cos(-kTwoPi / length);
            const float stepImag = std::sin(-kTwoPi / length);
            for (size_t start = 0; start < kFrameSamples; start += length) {
                float twiddleReal = 1.0f;
                float twiddleImag = 0.0f;
                for (size_t j = 0; j < length / 2; ++j) {
                    const size_t first = start + j;
                    const size_t second = first + length / 2;
                    const float real = _real[second] * twiddleReal - _imag[second] * twiddleImag;
                    const float imag = _real[second] * twiddleImag + _imag[second] * twiddleReal;
                    _real[second] = _real[first] - real;
                    _imag[second] = _imag[first] - imag;
                    _real[first] += real;
                    _imag[first] += imag;
                    const float next = twiddleReal * stepReal - twiddleImag * stepImag;
                    twiddleImag = twiddleReal * stepImag + twiddleImag * stepReal;
                    twiddleReal = next;
                }
            }
        }
    }

    void analyzeSpectrum(float dt, size_t count)
    {
        for (float& value : _power) value = 0.0f;
        float windowSum = _windowSum;
        if (count && count != kFrameSamples) {
            windowSum = 0.0f;
            for (size_t i = 0; i < count; ++i)
                windowSum += 0.5f - 0.5f * std::cos(kTwoPi * i / std::max(size_t(1), count - 1));
        }
        const float normalization = windowSum > 0.0f ? 2.0f / windowSum : 0.0f;
        for (size_t channel = 0; channel < 2; ++channel) {
            const float* samples = channel ? _frame.right : _frame.left;
            for (size_t i = 0; i < kFrameSamples; ++i) {
                float window = _window[i];
                if (count && count != kFrameSamples)
                    window = i < count ? 0.5f - 0.5f * std::cos(kTwoPi * i / std::max(size_t(1), count - 1)) : 0.0f;
                _real[i] = samples[i] * window;
                _imag[i] = 0.0f;
            }
            fft();
            for (size_t bin = 1; bin <= kFrameSamples / 2; ++bin) {
                // The Nyquist bin has no negative-frequency partner.
                const float scale = bin == kFrameSamples / 2 ? normalization * 0.5f : normalization;
                _power[bin] += (_real[bin] * _real[bin] + _imag[bin] * _imag[bin]) * scale * scale * 0.5f;
            }
        }

        for (size_t band = 0; band < kSpectrumBands; ++band) {
            // Low bands share a bin when their width is below the native
            // 62.5 Hz FFT resolution. Both channels contribute power, so
            // opposite phase stereo never disappears through mono cancellation.
            const size_t first = std::max(size_t(1), static_cast<size_t>(std::floor(_bandEdges[band])));
            const size_t last = std::min(kFrameSamples / 2,
                static_cast<size_t>(std::ceil(_bandEdges[band + 1])));
            float maxPower = 0.0f;
            for (size_t bin = first; bin <= last; ++bin)
                maxPower = std::max(maxPower, _power[bin]);
            const float target = clamp((toDb(std::sqrt(maxPower)) + _frame.spectrumGainDb + 60.0f)
                                       / 60.0f, 0.0f, 1.0f) * _visualGate;
            _frame.spectrum[band] = envelope(_frame.spectrum[band], target, dt, 0.022f, 0.20f);
            if (_frame.spectrum[band] >= _frame.spectrumPeak[band]) {
                _frame.spectrumPeak[band] = _frame.spectrum[band];
                _peakHold[band] = 0.20f;
            } else if (_peakHold[band] > 0.0f) {
                _peakHold[band] -= dt;
            } else {
                _frame.spectrumPeak[band] = std::max(_frame.spectrum[band],
                    _frame.spectrumPeak[band] - 0.80f * dt);
            }
        }
    }
};

} // namespace audio_meter
