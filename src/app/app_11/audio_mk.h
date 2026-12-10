// MeowKit adapter for the Lyrebird engine. See THIRD_PARTY.md for attribution.
#pragma once

#include <atomic>
#include <stdint.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "../../bsp/devices.h"
#include "engine/syrinx.h"

namespace meow_lyrebird {

constexpr uint32_t SampleRate = 22050;
constexpr int TagCount = 32;

// Published only between complete audio blocks. The display never reads the
// live oscillator or chorus state while the audio core is modifying it.
struct Snapshot {
    int slot = 0, slotCount = 0, rosterSize = 0, voiceCount = 0;
    bool paused = false, solo = false, ready = false, fault = false;
    int volume = 55; // user percentage; DAC output is bounded by SPK_VOLUME_MAX
    float load = 0.0f, level = 0.0f;
    SyrinxVoiceInfo voices[SYRINX_MAX_VOICES]{};
    int16_t speciesByTag[TagCount]{};
    char label[80]{};
    uint32_t generation = 0;
};

class Audio {
public:
    Audio() = default;
    ~Audio() { end(); }
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool begin(DEVICES* device);
    void end();
    bool snapshot(Snapshot& out) const;
    bool stepSlot(int delta);
    bool setSlot(int slot);
    bool toggleMode();
    bool setPaused(bool paused);
    bool togglePause();
    bool setVolume(int percent);
    bool adjustVolume(int delta);

private:
    enum class CommandType : uint8_t { Step, Slot, Mode, Pause, TogglePause, Volume, AdjustVolume };
    struct Command { CommandType type; int value; };
    DEVICES* _device = nullptr;
    speaker_config_t _savedConfig{};
    QueueHandle_t _commands = nullptr, _snapshots = nullptr;
    SemaphoreHandle_t _started = nullptr, _stopped = nullptr;
    TaskHandle_t _task = nullptr;
    std::atomic<bool> _stop{false};
    bool _suspended = false, _speakerOwned = false;
    bool _ampOn = false, _resetGain = false;
    Snapshot _state{}; // audio task is the sole writer after begin()

    bool send(CommandType type, int value = 0);
    static void taskEntry(void* self);
    void run();
    void handle(const Command& command);
    void pause(bool paused);
    void amplifier(bool enabled);
    void discardQueuedAudio();
    void publish();
};

} // namespace meow_lyrebird
