// MK App11: Lyrebird. The engine and song geometry originate from
// sha5b/M5Stack-Lyrebird (CC BY-NC-SA 4.0); see THIRD_PARTY.md.
#include "lyrebird.h"
#include "lyrebird_view.h"
#include <new>
#include <algorithm>

namespace MOONCAKE::APPS {
namespace {
template<class Canvas>
void drawMessage(Canvas& c, const char* title, const char* detail) {
    using namespace meow_lyrebird;
    c.fillScreen(view::Background);
    c.startWrite();
    type::draw(c, title, (320 - type::width(title, type::Style::Title)) / 2, 91,
               view::Text, view::Background, type::Style::Title);
    type::draw(c, detail, (320 - type::width(detail, type::Style::Caption)) / 2, 125,
               view::Secondary, view::Background, type::Style::Caption);
    c.endWrite();
}
}
App11::App11(DEVICES* device) : _device(device) { setAppInfo().name = "Lyrebird"; }
void App11::onOpen() {
    _loading = true; _failed = false;
    _lastFrame = _generation = 0; _lastSlot = -1; _labelSince = millis();
    _lastVolume = -1; _volumeChanged = 0;
    _aPress = _bPress = 0; _volumeDisplay = 55;
    _input.reset(); _snapshot = meow_lyrebird::Snapshot{};
    drawMessage(_device->Lcd, "Lyrebird", "Preparing the dawn chorus");
}
void App11::fail(const char* message) {
    _audio.end(); _galaxy.end(); _canvas.reset();
    _loading = false; _failed = true;
    drawMessage(_device->Lcd, message, "Hold B to exit");
}
void App11::initialize() {
    _canvas.reset(new (std::nothrow) LGFX_Sprite(&_device->Lcd));
    if (!_canvas) { fail("Display memory unavailable"); return; }
    _canvas->setPsram(true); _canvas->setColorDepth(16);
    if (!_canvas->createSprite(320, 240) ||
        !_galaxy.begin(_canvas.get(), meow_lyrebird::view::PlotX, meow_lyrebird::view::PlotY,
                       meow_lyrebird::view::PlotW, meow_lyrebird::view::PlotH)) {
        fail("Display memory unavailable"); return;
    }
    if (!_audio.begin(_device)) { fail("Audio initialization failed"); return; }
    _loading = false;
}
void App11::onRunning() {
    const auto now = millis();
    auto& b = _device->button;
    const uint8_t keys = (b.A.state() == Button_Class::PRESSED ? 1 : 0) |
        (b.B.state() == Button_Class::PRESSED ? 2 : 0) |
        (b.Up.state() == Button_Class::PRESSED ? 4 : 0) |
        (b.Down.state() == Button_Class::PRESSED ? 8 : 0) |
        (b.Left.state() == Button_Class::PRESSED ? 16 : 0) |
        (b.Right.state() == Button_Class::PRESSED ? 32 : 0);
    const auto actions = _input.update(keys, now);
    if (_loading) { initialize(); delay(1); return; }
    if (_failed) { delay(4); return; }
    if (actions.bird) _audio.stepSlot(actions.bird);
    if (actions.volume) _audio.adjustVolume(actions.volume);
    if (actions.mode) _audio.toggleMode();
    if (actions.pause) _audio.togglePause();
    if (actions.all) _audio.setSlot(0);
    if (now - _lastFrame >= 40 && _audio.snapshot(_snapshot)) {
        _lastFrame = now;
        if (_snapshot.fault) { fail("Audio playback stopped"); return; }
        if (_lastSlot != _snapshot.slot) { _labelSince = now; _lastSlot = _snapshot.slot; }
        if (_generation != _snapshot.generation) {
            _generation = _snapshot.generation; _galaxy.reset();
        }
        draw(now, keys);
    }
    delay(1); // allow the display core's idle task to feed its watchdog
}
void App11::draw(uint32_t now, uint8_t keys) {
    using namespace meow_lyrebird;
    if (_lastVolume < 0) _volumeDisplay = _snapshot.volume;
    else if (_lastVolume != _snapshot.volume) _volumeChanged = now;
    _lastVolume = _snapshot.volume;
    _volumeDisplay += (_snapshot.volume - _volumeDisplay) * 0.34f;
    _aPress += (((keys & 1) ? 1.0f : 0.0f) - _aPress) * 0.42f;
    _bPress += (((keys & 2) ? 1.0f : 0.0f) - _bPress) * 0.42f;

    // Compose the saved song picture and chrome before the single LCD transfer.
    // Pausing reuses the last picture and leaves its geometry/clock untouched.
    auto& c = *_canvas;
    c.fillSprite(view::Background);
    if (_snapshot.paused) _galaxy.present(); else _galaxy.frame(_snapshot);
    view::Screen screen;
    screen.name = _snapshot.label; screen.now = now; screen.nameSince = _labelSince;
    screen.slot = _snapshot.slot; screen.total = _snapshot.slotCount;
    screen.roster = _snapshot.rosterSize; screen.volume = _snapshot.volume;
    screen.paused = _snapshot.paused; screen.solo = _snapshot.solo;
    screen.aPress = _aPress; screen.bPress = _bPress; screen.volumePosition = _volumeDisplay;
    screen.volumeHUD = _volumeChanged && now - _volumeChanged < 1100;
    view::draw(c, screen);
    c.pushSprite(0, 0);
}
void App11::onClose() {
    _audio.end(); _galaxy.end(); _canvas.reset();
    _input.reset(); _snapshot = meow_lyrebird::Snapshot{};
}
} // namespace MOONCAKE::APPS
