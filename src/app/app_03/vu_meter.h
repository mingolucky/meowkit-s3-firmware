/** App03 - Audio Meter: five stereo visualization modes. */
#pragma once
#include <mooncake.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "driver/i2s.h"
#include "../../bsp/devices.h"
#include "../../bsp/audio/ES7210_Class.hpp"
#include "audio_meter_view.h"
#include "audio_meter_particles.h"

namespace MOONCAKE::APPS {
class App03 : public mooncake::AppAbility {
public:
    explicit App03(DEVICES* device);
    void onOpen() override;
    void onRunning() override;
    void onClose() override;
private:
    enum class InitState : uint8_t { Idle, Loading, Ready, Failed };
    DEVICES* _device;
    InitState _initState = InitState::Idle;
    ES7210_Class _codec;
    bool _codecReady = false;
    bool _i2sReady = false;
    LGFX_Sprite* _canvas = nullptr;
    audio_meter::view::AnalogVu _dial;
    audio_meter::view::Particles _particles;
    audio_meter::Processor* _processor = nullptr;
    audio_meter::AudioFrame _frame {};
    audio_meter::view::Animation _animation {};
    audio_meter::view::Readouts _readouts {};
    QueueHandle_t _frames = nullptr;
    TaskHandle_t _captureTask = nullptr;
    std::atomic<bool> _taskRun {false};
    std::atomic<bool> _captureStopped {true};
    std::atomic<uint32_t> _lastCaptureMs {0};
    uint32_t _lastFrameMs = 0;
    bool _presented = false;
    bool _lastLive = false;
    uint8_t _mode = 0;
    bool _bPending = false;
    void _doHeavyInit();
    void _fail(const char* message);
    void _releaseResources();
    static void _captureTaskEntry(void* arg);
    void _captureLoop();
};
}
