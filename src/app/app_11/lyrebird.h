#pragma once
#include <mooncake.h>
#include "../../bsp/devices.h"
#include "audio_mk.h"
#include "galaxy_mk.h"
#include "lyrebird_input.h"
#include <memory>

namespace MOONCAKE::APPS {
class App11 : public mooncake::AppAbility {
public:
    explicit App11(DEVICES* device);
    void onOpen() override;
    void onRunning() override;
    void onClose() override;
private:
    DEVICES* _device;
    meow_lyrebird::Audio _audio;
    meow_lyrebird::Galaxy _galaxy;
    meow_lyrebird::Input _input;
    meow_lyrebird::Snapshot _snapshot{};
    std::unique_ptr<LGFX_Sprite> _canvas;
    bool _loading = true, _failed = false;
    uint32_t _lastFrame = 0, _generation = 0, _labelSince = 0;
    uint32_t _volumeChanged = 0;
    int _lastSlot = -1, _lastVolume = -1;
    float _aPress = 0, _bPress = 0, _volumeDisplay = 55;
    void initialize();
    void draw(uint32_t now, uint8_t keys);
    void fail(const char* message);
};
} // namespace MOONCAKE::APPS
