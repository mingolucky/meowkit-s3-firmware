// MeowKit audio ownership and streaming backend for Lyrebird.
// The oscillator and corpus remain upstream Lyrebird; see THIRD_PARTY.md.
#include "audio_mk.h"
#include "engine/chorus.h"
#include "../../system/system_sound.h"
#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace meow_lyrebird {
namespace {
constexpr int BlockFrames = 256; // 11.61 ms at the native synth rate
constexpr int AudioCore = 0;
constexpr UBaseType_t AudioPriority = 3;
constexpr uint32_t WriteTimeoutMs = 60;
int percent(int value) { return std::max(0, std::min(100, value)); }
}

bool Audio::begin(DEVICES* device) {
    if (_device) {
        Snapshot current;
        return _device == device && _speakerOwned && snapshot(current) &&
               current.ready && !current.fault;
    }
    if (!device) return false;
    _device = device;
    _savedConfig = device->speaker.config();
    _state = Snapshot{};
    _stop.store(false);
    _ampOn = false;
    _resetGain = false;
    system_sound_suspend();
    _suspended = true;
    // A decoder that failed to acknowledge suspension still owns the driver.
    // Do not uninstall its I2S peripheral underneath it.
    if (device->speaker.isEnabled()) { end(); return false; }

    _commands = xQueueCreate(16, sizeof(Command));
    _snapshots = xQueueCreate(1, sizeof(Snapshot));
    _started = xSemaphoreCreateBinary();
    _stopped = xSemaphoreCreateBinary();
    if (!_commands || !_snapshots || !_started || !_stopped) { end(); return false; }

    auto& config = device->speaker.config();
    config.sample_rate = SampleRate;
    config.bits_per_sample = 16;
    config.i2s_port = I2S_NUM_0;
    config.dma_buf_len = BlockFrames;
    config.dma_buf_count = 8;
    _speakerOwned = true; // also clean up a partially initialized codec on failure
    if (!device->speaker.begin(&In_I2C) || !device->speaker.setMute(true) ||
        !device->speaker.setVolume(SPK_VOLUME_MAX) ||
        !device->io_exp.digitalWrite(HAL_IOEXP_PA_EN, LOW)) {
        end(); return false;
    }
    if (xTaskCreatePinnedToCore(taskEntry, "lyrebird_audio", 8192, this,
                                AudioPriority, &_task, AudioCore) != pdPASS) {
        _task = nullptr; end(); return false;
    }
    Snapshot initial;
    if (xSemaphoreTake(_started, pdMS_TO_TICKS(1500)) != pdTRUE ||
        !snapshot(initial) || !initial.ready || initial.fault) {
        end(); return false;
    }
    return true;
}

void Audio::end() {
    _stop.store(true);
    if (_task) {
        // Writes have a 60 ms timeout; rendering owns no external mutex. The
        // acknowledgement is sent after the engine and amplifier are silent.
        const bool acknowledged = _stopped &&
            xSemaphoreTake(_stopped, pdMS_TO_TICKS(2000)) == pdTRUE;
        if (!acknowledged) Serial.println("[Lyrebird] audio task stop timed out");
        if (acknowledged) {
            // The semaphore may wake this core before taskEntry reaches its
            // final suspend. Let the worker leave xSemaphoreGive first, so no
            // queue/semaphore object is freed from underneath that call.
            while (eTaskGetState(_task) != eSuspended) vTaskDelay(1);
        }
        vTaskDelete(_task);
        _task = nullptr;
    }
    if (_device && _speakerOwned) {
        _device->speaker.setMute(true);
        _device->io_exp.digitalWrite(HAL_IOEXP_PA_EN, LOW);
        _device->speaker.end();
        _device->speaker.config() = _savedConfig;
    }
    _speakerOwned = false;
    _ampOn = false;
    if (_commands) { vQueueDelete(_commands); _commands = nullptr; }
    if (_snapshots) { vQueueDelete(_snapshots); _snapshots = nullptr; }
    if (_started) { vSemaphoreDelete(_started); _started = nullptr; }
    if (_stopped) { vSemaphoreDelete(_stopped); _stopped = nullptr; }
    if (_suspended && !system_sound_resume())
        Serial.println("[Lyrebird] system audio restore failed");
    _suspended = false;
    _device = nullptr;
}

bool Audio::snapshot(Snapshot& out) const {
    return _snapshots && xQueuePeek(_snapshots, &out, 0) == pdTRUE;
}
bool Audio::send(CommandType type, int value) {
    if (!_commands || !_task || _stop.load()) return false;
    const Command command{type, value};
    return xQueueSend(_commands, &command, 0) == pdTRUE;
}
bool Audio::stepSlot(int delta) { return send(CommandType::Step, delta); }
bool Audio::setSlot(int slot) { return send(CommandType::Slot, slot); }
bool Audio::toggleMode() { return send(CommandType::Mode); }
bool Audio::setPaused(bool value) { return send(CommandType::Pause, value ? 1 : 0); }
bool Audio::togglePause() { return send(CommandType::TogglePause); }
bool Audio::setVolume(int value) { return send(CommandType::Volume, percent(value)); }
bool Audio::adjustVolume(int delta) {
    return send(CommandType::AdjustVolume, std::max(-100, std::min(100, delta)));
}

void Audio::amplifier(bool enabled) {
    if (_ampOn == enabled) return;
    bool ok = _device->speaker.setMute(true);
    if (enabled) {
        ok = _device->io_exp.digitalWrite(HAL_IOEXP_PA_EN, HIGH) && ok;
        vTaskDelay(pdMS_TO_TICKS(12));
        ok = _device->speaker.setMute(false) && ok;
    } else {
        vTaskDelay(pdMS_TO_TICKS(4));
        ok = _device->io_exp.digitalWrite(HAL_IOEXP_PA_EN, LOW) && ok;
    }
    _ampOn = enabled;
    if (!ok) _state.fault = true;
}

void Audio::pause(bool paused) {
    if (_state.paused == paused) return;
    _state.paused = paused;
    _resetGain = true;
    if (paused) {
        chorusSetEnabled(false);
        amplifier(false);
        i2s_zero_dma_buffer(I2S_NUM_0);
        i2s_stop(I2S_NUM_0);
        _state.level = 0.0f;
        _state.load = 0.0f;
    } else {
        i2s_zero_dma_buffer(I2S_NUM_0);
        if (i2s_start(I2S_NUM_0) != ESP_OK) { _state.fault = true; return; }
        amplifier(_state.volume > 0);
        chorusSetEnabled(true);
    }
}

void Audio::discardQueuedAudio() {
    // A changed bird/mode has a new visual generation. Drop the previous
    // generation's queued PCM as well (up to eight DMA blocks), while muted.
    amplifier(false);
    i2s_zero_dma_buffer(I2S_NUM_0);
    _resetGain = true;
}

void Audio::handle(const Command& command) {
    switch (command.type) {
    case CommandType::Step:
        chorusSetSlot(chorusSlot() + command.value % chorusSlotCount());
        ++_state.generation; discardQueuedAudio(); break;
    case CommandType::Slot:
        chorusSetSlot(command.value); ++_state.generation; discardQueuedAudio(); break;
    case CommandType::Mode:
        if (!chorusAllBirds()) {
            chorusSetMode(chorusMode() == MODE_CHORUS ? MODE_SOLO : MODE_CHORUS);
            ++_state.generation;
            discardQueuedAudio();
        }
        break;
    case CommandType::Pause: pause(command.value != 0); break;
    case CommandType::TogglePause: pause(!_state.paused); break;
    case CommandType::Volume: _state.volume = percent(command.value); break;
    case CommandType::AdjustVolume: _state.volume = percent(_state.volume + command.value); break;
    }
}

void Audio::publish() {
    _state.slot = chorusSlot();
    _state.slotCount = chorusSlotCount();
    _state.rosterSize = chorusRosterSize();
    _state.solo = !chorusAllBirds() && chorusMode() == MODE_SOLO;
    _state.voiceCount = syrinxSnapshot(_state.voices, SYRINX_MAX_VOICES);
    for (int tag = 0; tag < TagCount; ++tag)
        _state.speciesByTag[tag] = static_cast<int16_t>(chorusSpeciesForTag(tag));
    std::strncpy(_state.label, chorusLabel(), sizeof(_state.label) - 1);
    _state.label[sizeof(_state.label) - 1] = '\0';
    xQueueOverwrite(_snapshots, &_state);
}

void Audio::taskEntry(void* context) {
    auto* self = static_cast<Audio*>(context);
    self->run();
    xSemaphoreGive(self->_stopped);
    // The owner deletes this task after the acknowledgement. Suspending here
    // avoids handing it a stale handle after a self-deleting task frees its TCB.
    vTaskSuspend(nullptr);
}

void Audio::run() {
    syrinxInit(static_cast<float>(SampleRate));
    chorusInit();
    _state.generation = 1;
    _state.ready = true;
    amplifier(_state.volume > 0);
    publish();
    xSemaphoreGive(_started);

    float samples[BlockFrames];
    int16_t stereo[BlockFrames * 2];
    float gain = 0.0f;
    const float blockMicros = static_cast<float>(BlockFrames) * 1.0e6f / SampleRate;
    while (!_stop.load() && !_state.fault) {
        Command command;
        if (_state.paused) {
            if (xQueueReceive(_commands, &command, pdMS_TO_TICKS(20)) == pdTRUE)
                handle(command);
            gain = 0.0f;
        }
        while (xQueueReceive(_commands, &command, 0) == pdTRUE) handle(command);
        if (_stop.load() || _state.fault) break;
        if (_state.paused) { publish(); continue; }

        if (_resetGain) { gain = 0.0f; _resetGain = false; }
        if (!_ampOn && _state.volume > 0) {
            i2s_zero_dma_buffer(I2S_NUM_0);
            amplifier(true);
        }
        chorusTick();
        const uint32_t started = micros();
        syrinxRender(samples, BlockFrames);
        const float target = _state.volume * 0.01f;
        // Smooth software gain avoids an abrupt waveform step on a volume
        // change. The codec stays at the BSP's calibrated maximum throughout.
        const float increment = (target - gain) / BlockFrames;
        for (int n = 0; n < BlockFrames; ++n) {
            gain += increment;
            float value = samples[n] * gain;
            if (!std::isfinite(value)) value = 0.0f;
            value = std::max(-1.0f, std::min(1.0f, value));
            const int16_t pcm = static_cast<int16_t>(std::lround(value * 32767.0f));
            stereo[n * 2] = stereo[n * 2 + 1] = pcm;
        }
        gain = target;
        const float used = static_cast<float>(micros() - started) / blockMicros;
        _state.load = _state.load * 0.9f + used * 0.1f;
        _state.level = syrinxLastLevel() * target;

        size_t written = 0;
        const esp_err_t error = i2s_write(I2S_NUM_0, stereo, sizeof(stereo), &written,
                                         pdMS_TO_TICKS(WriteTimeoutMs));
        if (error != ESP_OK || written != sizeof(stereo)) _state.fault = true;
        if (_state.volume == 0 && _ampOn) {
            amplifier(false);
            i2s_zero_dma_buffer(I2S_NUM_0);
        }
        publish();
        // Also yields when a dense song consumes its entire DMA interval.
        vTaskDelay(1);
    }
    chorusSetEnabled(false);
    syrinxPanic();
    amplifier(false);
    i2s_zero_dma_buffer(I2S_NUM_0);
    i2s_stop(I2S_NUM_0);
    _state.ready = false;
    _state.voiceCount = 0;
    _state.level = 0.0f;
    publish();
}
} // namespace meow_lyrebird
