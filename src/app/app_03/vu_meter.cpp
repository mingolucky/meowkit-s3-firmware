#include "vu_meter.h"
#include "audio_meter_view.h"
#include "../../system/system_sound.h"
#include <new>

namespace MOONCAKE::APPS {
namespace {
constexpr uint8_t kModeCount = 5, kParticleMode = 4;
}

App03::App03(DEVICES* device) : _device(device) {
    setAppInfo().name = "Audio Meter";
}

void App03::onOpen() {
    // ADC RX and system DAC TX share clock pins; suspend the DAC first.
    system_sound_suspend();
    _initState = InitState::Loading;
    _mode = 0;
    _bPending = false;
    _frame = audio_meter::AudioFrame {};
    _lastFrameMs = 0;
    _presented = false;
    _lastLive = false;
    _animation.reset();
    _readouts.reset();
    _lastCaptureMs.store(0);
    _device->button.A.hasChanged(); // discard the launch press
    _device->button.B.hasChanged();
}

void App03::_fail(const char* message) {
    _releaseResources();
    auto& lcd = _device->Lcd;
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextFont(2);
    lcd.setTextSize(1);
    lcd.setTextColor(TFT_RED, TFT_BLACK);
    lcd.drawCentreString(message, 160, 94);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.drawCentreString("Hold B to exit", 160, 132);
    _initState = InitState::Failed;
}

void App03::_doHeavyInit() {
    _canvas = new (std::nothrow) LGFX_Sprite(&_device->Lcd);
    _processor = new (std::nothrow) audio_meter::Processor;
    _frames = xQueueCreate(1, sizeof(audio_meter::AudioFrame));
    if (!_canvas || !_processor || !_frames) { _fail("Audio memory unavailable"); return; }
    _canvas->setPsram(true);
    _canvas->setColorDepth(16);
    if (!_canvas->createSprite(320, 240)) { _fail("Display memory unavailable"); return; }
    if (!_dial.begin()) { _fail("Meter artwork unavailable"); return; }

    _codecReady = true; // clean up a partially initialized codec too
    if (!_codec.begin(audio_meter::kSampleRate, ES7210_BIT_16, ES7210_FMT_I2S)
        || !_codec.selectMic(ES7210_MIC1 | ES7210_MIC2)
        || !_codec.setGain(ES7210_GAIN_30DB) || !_codec.start()) {
        _fail("ES7210 init failed"); return;
    }
    i2s_config_t cfg = {};
    cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
    cfg.sample_rate = audio_meter::kSampleRate;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = 6;
    cfg.dma_buf_len = audio_meter::kFrameSamples;
    cfg.use_apll = true;
    if (i2s_driver_install(I2S_NUM_1, &cfg, 0, nullptr) != ESP_OK) {
        _fail("I2S install failed"); return;
    }
    _i2sReady = true;
    i2s_pin_config_t pins = {};
    pins.mck_io_num = HAL_PIN_I2S_MCLK;
    pins.bck_io_num = HAL_PIN_I2S_BCLK;
    pins.ws_io_num = HAL_PIN_I2S_WS;
    pins.data_out_num = I2S_PIN_NO_CHANGE;
    pins.data_in_num = HAL_PIN_I2S_DIN;
    if (i2s_set_pin(I2S_NUM_1, &pins) != ESP_OK || i2s_start(I2S_NUM_1) != ESP_OK) {
        _fail("I2S start failed"); return;
    }
    _taskRun.store(true);
    _captureStopped.store(false);
    if (xTaskCreatePinnedToCore(_captureTaskEntry, "audio_meter", 6144,
                              this, 2, &_captureTask, 0) != pdPASS) {
        _taskRun.store(false);
        _captureStopped.store(true);
        _fail("Capture task failed"); return;
    }
    _initState = InitState::Ready;
}

void App03::_releaseResources() {
    _particles.end();
    _taskRun.store(false);
    if (_captureTask) {
        // Reads are bounded to 60ms; keep the queue and DSP alive until stopped.
        for (int n = 0; n < 30 && !_captureStopped.load(); ++n)
            vTaskDelay(pdMS_TO_TICKS(10));
        if (!_captureStopped.load()) vTaskDelete(_captureTask);
        _captureTask = nullptr;
        _captureStopped.store(true);
    }
    if (_i2sReady) {
        i2s_stop(I2S_NUM_1);
        i2s_driver_uninstall(I2S_NUM_1);
        _i2sReady = false;
    }
    if (_codecReady) {
        _codec.stop(); _codec.end(); _codecReady = false;
    }
    if (_frames) { vQueueDelete(_frames); _frames = nullptr; }
    delete _processor; _processor = nullptr;
    _dial.end();
    if (_canvas) { _canvas->deleteSprite(); delete _canvas; _canvas = nullptr; }
}

void App03::onClose() {
    _releaseResources();
    _initState = InitState::Idle;
    _device->Lcd.fillScreen(TFT_BLACK);
    if (!system_sound_resume()) Serial.println("[Audio Meter] System audio restore failed");
}

void App03::onRunning() {
    if (_device->button.B.isLongPress()) { close(); return; }
    if (_initState == InitState::Loading) { _doHeavyInit(); return; }
    if (_initState != InitState::Ready) { delay(1); return; }
    const bool forward = _device->button.A.pressed();
    if (_device->button.B.pressed()) _bPending = true;
    const bool bReleased = _device->button.B.released();
    const bool backward = bReleased && _bPending;
    if (bReleased) _bPending = false;
    // B changes mode on release, so holding B exits without changing modes.
    const bool changed = forward != backward;
    if (changed) {
        if (_mode == kParticleMode) {
            _particles.end();
            _animation.reset();
            _readouts.reset();
        }
        _mode = (_mode + (forward ? 1 : kModeCount - 1)) % kModeCount;
        if (_mode == kParticleMode && !_particles.begin()) {
            _fail("Particle memory unavailable"); return;
        }
    }
    const uint32_t now = millis();
    // The particle field uses a full-screen 30-Hz frame; other views use 50 Hz.
    const uint32_t framePeriod = _mode == kParticleMode ? 33 : 20;
    if (!changed && now - _lastFrameMs < framePeriod) { delay(1); return; }
    const float dt = _lastFrameMs ? (now - _lastFrameMs) * 0.001f : 0.02f;
    _lastFrameMs = now;
    xQueueReceive(_frames, &_frame, 0);
    const uint32_t lastAudio = _lastCaptureMs.load();
    const bool live = lastAudio && millis() - lastAudio < 400;
    if (!live) _frame = audio_meter::AudioFrame {};
    if (_mode == kParticleMode) {
        _particles.render(*_canvas, _frame, live, dt);
        _device->Lcd.clearClipRect();
        _canvas->pushSprite(&_device->Lcd, 0, 0);
        _presented = true;
        _lastLive = live;
        delay(1);
        return;
    }
    const bool readoutsChanged = _readouts.update(_frame, dt, live);
    audio_meter::view::render(*_canvas, _mode, _frame, live, _dial, &_animation, dt, &_readouts);
    auto& lcd = _device->Lcd;
    int32_t clipX, clipY, clipW, clipH;
    lcd.getClipRect(&clipX, &clipY, &clipW, &clipH);
    const bool full = changed || !_presented || live != _lastLive;
    if (full) {
        lcd.clearClipRect();
        _canvas->pushSprite(&lcd, 0, 0);
    } else {
        if (_mode == 0) {
            const auto& area = vu_meter::movingArea;
            lcd.setClipRect(area.x, area.y, area.w, area.h);
        } else {
            lcd.setClipRect(audio_meter::view::plotX, audio_meter::view::plotY,
                            audio_meter::view::plotW, audio_meter::view::plotH);
        }
        _canvas->pushSprite(&lcd, 0, 0);
        if (_mode != 0 && readoutsChanged) {
            lcd.setClipRect(audio_meter::view::metricsX, audio_meter::view::metricsY,
                            audio_meter::view::metricsW, audio_meter::view::metricsH);
            _canvas->pushSprite(&lcd, 0, 0);
        }
    }
    lcd.setClipRect(clipX, clipY, clipW, clipH);
    _presented = true;
    _lastLive = live;
    // Let core 1's idle task run even when a slow frame overruns its budget.
    delay(1);
}

void App03::_captureTaskEntry(void* arg) {
    auto* self = static_cast<App03*>(arg);
    self->_captureLoop();
    self->_captureStopped.store(true);
    vTaskDelete(nullptr);
}

void App03::_captureLoop() {
    int16_t pcm[audio_meter::kFrameSamples * 2];
    while (_taskRun.load()) {
        size_t bytesRead = 0;
        if (i2s_read(I2S_NUM_1, pcm, sizeof(pcm), &bytesRead, pdMS_TO_TICKS(60)) != ESP_OK
            || bytesRead < 2 * sizeof(int16_t)) continue;
        // Keep both I2S slots separate through DC removal, analysis and display.
        const auto& frame = _processor->process(pcm, bytesRead / (2 * sizeof(int16_t)));
        xQueueOverwrite(_frames, &frame);
        _lastCaptureMs.store(millis());
    }
}
}
