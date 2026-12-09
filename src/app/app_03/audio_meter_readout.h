#pragma once
#include "audio_meter_dsp.h"

namespace audio_meter::view {

// A readable numerical snapshot, independent of the instrument's animation.
// Values are held for half a second while a new measurement window accumulates.
// Only display readings are averaged; the PCM, meters and FFT are untouched.
class Readouts {
public:
    static constexpr float kWindowSeconds = 0.5f;
    float rmsDb[2] = {kSilenceDb, kSilenceDb};
    float peakDb = kSilenceDb;
    float correlation = 0;
    bool valid = false;
    bool phaseValid = false;
    float momentaryLufs = kSilenceDb;
    float integratedLufs = kSilenceDb;
    bool momentaryValid = false;
    bool integratedValid = false;

    void reset() { *this = Readouts{}; }

    // Returns true when the visible snapshot changes. A first live frame is
    // shown immediately, then the numbers change at most twice per second.
    bool update(const AudioFrame& frame, float dt, bool live) {
        if (!live || !frame.sampleCount) {
            const bool changed = valid;
            reset();
            return changed;
        }

        if (!std::isfinite(dt) || dt <= 0) dt = 0.02f;
        dt = std::min(dt, 0.1f); // do not count a stalled UI as measured audio
        const float leftPower = power(frame.rmsDb[0]);
        const float rightPower = power(frame.rmsDb[1]);
        const float peak = std::max(cleanDb(frame.peakDb[0]), cleanDb(frame.peakDb[1]));
        const bool hasPhase = cleanDb(frame.rmsDb[0]) > -90 && cleanDb(frame.rmsDb[1]) > -90
                           && std::isfinite(frame.correlation);
        const float phase = hasPhase ? std::max(-1.0f, std::min(1.0f, frame.correlation)) : 0;
        bool published = false;
        if (!valid) {
            rmsDb[0] = cleanDb(frame.rmsDb[0]);
            rmsDb[1] = cleanDb(frame.rmsDb[1]);
            peakDb = peak;
            correlation = phase;
            phaseValid = hasPhase;
            valid = true;
            published = true;
            loudnessSnapshot(frame);
        }

        _time += dt;
        _energy[0] += leftPower * dt;
        _energy[1] += rightPower * dt;
        _peak = std::max(_peak, peak);
        if (hasPhase) {
            const float weight = std::sqrt(leftPower * rightPower) * dt;
            _phaseSum += phase * weight;
            _phaseWeight += weight;
        }
        if (_time + 1e-6f >= kWindowSeconds) {
            rmsDb[0] = db(_energy[0] / _time);
            rmsDb[1] = db(_energy[1] / _time);
            peakDb = _peak;
            phaseValid = _phaseWeight > 1e-12f;
            correlation = phaseValid ? std::max(-1.0f, std::min(1.0f, _phaseSum / _phaseWeight)) : 0;
            clearWindow();
            published = true;
            loudnessSnapshot(frame);
        }
        return published;
    }

private:
    void loudnessSnapshot(const AudioFrame& frame) {
        momentaryValid = frame.momentaryValid && std::isfinite(frame.momentaryLufs);
        integratedValid = frame.integratedValid && std::isfinite(frame.integratedLufs);
        momentaryLufs = momentaryValid ? frame.momentaryLufs : kSilenceDb;
        integratedLufs = integratedValid ? frame.integratedLufs : kSilenceDb;
    }
    float _time = 0;
    float _energy[2] = {};
    float _peak = kSilenceDb;
    float _phaseSum = 0;
    float _phaseWeight = 0;

    static float cleanDb(float value) {
        return std::isfinite(value) ? std::max(kSilenceDb, std::min(0.0f, value)) : kSilenceDb;
    }
    static float power(float value) {
        value = cleanDb(value);
        return value <= kSilenceDb ? 0.0f : std::pow(10.0f, value * 0.1f);
    }
    static float db(float value) {
        return value > 0 ? cleanDb(10.0f * std::log10(value)) : kSilenceDb;
    }
    void clearWindow() {
        _time = 0;
        _energy[0] = _energy[1] = 0;
        _peak = kSilenceDb;
        _phaseSum = _phaseWeight = 0;
    }
};
}
