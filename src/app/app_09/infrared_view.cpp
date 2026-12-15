#include "infrared.h"
#include "infrared_categories.h"
#include "infrared_ui_data.h"

namespace MOONCAKE::APPS {
using namespace meow_ir::ui;
namespace {
// Static 180x64 remote / IR / receiver illustration. Draw only on scene changes.
template<typename LCD>
void drawLearnIllustration(LCD& lcd, int x, int y) {
    constexpr uint16_t shell = 0xC618, rim = 0xE71C, button = 0xFFFF;
    constexpr uint16_t receiver = 0xBDF7, screen = 0x0000;
    constexpr uint16_t orange = 0xF246, lime = 0xD766;

    lcd.fillRoundRect(x + 16, y + 16, 41, 32, 5, shell);
    lcd.fillCircle(x + 16, y + 32, 16, shell);
    lcd.fillCircle(x + 15, y + 32, 11, rim);
    lcd.fillCircle(x + 15, y + 32, 6, button);
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            const uint16_t color = col == 2 && row == 0 ? orange :
                col == 2 && row == 2 ? lime : button;
            lcd.fillRoundRect(x + 28 + col * 9, y + 20 + row * 9, 7, 7, 2, color);
        }
    }

    // Fixed red-to-pink wave colors match the revised reference; no animation.
    constexpr int radii[] = {14, 26, 40};
    constexpr uint16_t waves[] = {0xF9C7, 0xFAEB, 0xFC71};
    for (int i = 0; i < 3; ++i)
        lcd.drawArc(x + 62, y + 32, radii[i], radii[i] - 5, 315, 45, waves[i]);

    lcd.fillRoundRect(x + 110, y, 70, 62, 8, receiver);
    lcd.fillRoundRect(x + 118, y + 8, 54, 40, 5, screen);
    lcd.fillRoundRect(x + 114, y + 53, 62, 9, 4, button);
    lcd.fillRect(x + 117, y + 60, 27, 4, receiver);
    lcd.fillRect(x + 159, y + 60, 13, 4, receiver);
    for (int i = 0; i < 3; ++i) {
        lcd.fillRect(x + 146 + i * 8, y + 54, 6, 4, lime);
        lcd.drawLine(x + 148 + i * 8, y + 54, x + 150 + i * 8, y + 57, receiver);
    }
}
} // namespace

void App09::_drawNameKeyboard() {
    auto& lcd = _device->Lcd;
    char count[12]; snprintf(count, sizeof(count), "%u/23", unsigned(strlen(_name)));
    lcd.setTextColor(hp::COL_DIM, hp::COL_BG);
    lcd.setCursor(16, 31); lcd.print(_symbols ? "Symbols" : _lowercase ? "Lowercase" : "Uppercase");
    lcd.setCursor(256, 31); lcd.print(count);
    lcd.drawRect(12, 49, 296, 22, hp::COL_FG);
    lcd.setTextColor(hp::COL_ACCENT, hp::COL_BG);
    lcd.setCursor(18, 52); lcd.print(_name);
    if (strlen(_name) < sizeof(_name) - 1) lcd.print('_');
    for (int i = 0; i < characterCount(_symbols); ++i) {
        const char c = keyCharacter(i, _symbols, _lowercase);
        char label[] = {c, 0};
        _drawButton(16 + (i % 10) * 29, 77 + (i / 10) * 26, 26, 23,
                    c == ' ' ? "SP" : label, i == _key);
    }
    const char* controls[] = {"Aa", _symbols ? "ABC" : "Sym", "Del", "Save"};
    for (int i = 0; i < 4; ++i)
        _drawButton(16 + i * 73, 184, 68, 23, controls[i], CharacterCells + i == _key);
}
void App09::_drawFooter(const char* left, const char* a, const char* b) {
    const String aHint = a && *a ? String("[A]") + a : String("");
    const String bHint = b && *b ? String("[B]") + b : String("");
    hp::drawFooter3(_device->Lcd, left, aHint.c_str(), bHint.c_str());
}
void App09::_drawButton(int x, int y, int w, int h, const char* label,
                        bool selected) {
    auto& lcd = _device->Lcd;
    uint16_t background = selected ? hp::COL_HL : hp::COL_BG;
    lcd.fillRect(x, y, w, h, background);
    lcd.drawRect(x, y, w, h, hp::COL_FG);
    lcd.setTextColor(selected ? hp::COL_BG : hp::COL_FG, background);
    String caption = label;
    if (caption.length() > 1) caption.replace("_", " ");
    caption = clipped(caption, (w - 6) / 8);
    lcd.setCursor(x + std::max(3, (w - int(caption.length()) * 8) / 2), y + (h - 16) / 2);
    lcd.print(caption);
}
void App09::_drawList(const char* title, const char* action) {
    auto& lcd = _device->Lcd;
    hp::drawHeader(lcd, title, _drawnTxBusy ? "TX" : nullptr, hp::COL_WARN);
    const bool power =
        _scene == Scene::Remote && _selected < int(_signals.size()) && _signals[_selected].powerOff;
    _drawFooter(power                                                                ? "R:Switch"
                : _scene == Scene::Files && !_libraryBrowser && !_saveScanToExisting ? "^v R:Del"
                                                                                     : "[^v]Select",
                action, _scene == Scene::Main ? "Exit" : "Back");
    const int count = _items.size();
    const int visible = _listVisible();
    meow_ir::listMove(0, count, visible, _selected, _top);
    if (!count) {
        if (_scene == Scene::SavedMatches) {
            hp::drawDialog(lcd,
                           _savedCheckUnavailable   ? "SD unavailable"
                           : _savedSearch.running() ? "Checking saved remotes..."
                                                    : "No matches found",
                           _savedSearch.incomplete() ? "Some files were not checked" : "B: Return to signal");
            return;
        }
        hp::drawDialog(lcd, "No items", _scene == Scene::Files ? "Check /infrared on SD" : "Learn a signal first");
        return;
    }
    for (int row = 0; row < visible && _top + row < count; ++row) {
        int index = _top + row;
        auto titleText = clipped(_items[index].title);
        if (_scene == Scene::Remote && index < int(_signals.size()) && _signals[index].powerOff)
            titleText = clipped(titleText, 21) + (_signals[index].powerNextOn ? "  Next: ON" : "  Next: OFF");
        hp::drawListItem(lcd, row, titleText.c_str(), index == _selected);
    }
    hp::drawScrollbar(lcd, count, _top, visible);
}
void App09::_draw() {
    _dirty = false; _lastDraw = millis(); _drawnTxBusy = _txBusy.load();
    auto& lcd = _device->Lcd;
    hp::drawChrome(lcd);
    lcd.setFont(&fonts::efontCN_16);
    switch (_scene) {
        case Scene::Main: _drawList("Infrared", "Enter"); break;
        case Scene::Files:
            _drawList(_saveScanToExisting ? "Add Signal To"
                      : _libraryBrowser   ? "Library File"
                                          : "Saved Remotes");
            break;
        case Scene::SaveScan:
            _drawList("Save Working Signal", "Choose");
            break;
        case Scene::SavedMatches:
            _drawList(_savedSearch.running()      ? "Saved Matches (checking)"
                      : _savedSearch.incomplete() ? "Saved Matches (partial)"
                                                  : "Saved Command Matches",
                      "File");
            break;
        case Scene::Remote:
            _drawList(clipped(_remoteName, 24).c_str(), _selected < int(_signals.size())
                                                            ? (_signals[_selected].powerOff ? "Send" : "Hold")
                                                            : "Enter");
            break;
        case Scene::Edit: _drawList("Edit Remote", "Select"); break;
        case Scene::ButtonSelect: _drawList(_editFor == EditFor::Rename ? "Rename Button" : "Delete Button", "Select"); break;
        case Scene::Move: _drawList(_moveIndex < 0 ? "Move: Pick Button" : "Move: Up / Down", _moveIndex < 0 ? "Pick" : "Save"); break;
        case Scene::Universal: _drawList("Universal Remotes", "Enter"); break;
        case Scene::Actions: _drawList(clipped(_libraryTitle, 24).c_str(), "Scan"); break;
        case Scene::Name:
            hp::drawHeader(lcd, _nameFor == NameFor::Power        ? "Name Power Toggle"
                                : _nameFor == NameFor::Learn      ? "Name the Button"
                                : _nameFor == NameFor::Button     ? "Rename Button"
                                : _nameFor == NameFor::ScanButton ? "Name the Button"
                                : _nameFor == NameFor::ScanRemote ? "Name New Remote"
                                                                  : "Rename Remote");
            _drawFooter("^v<> Move", _key == KeySave ? "Save" : "Key", "Back");
            _drawNameKeyboard();
            break;
        case Scene::Loading:
            hp::drawHeader(lcd, "Loading IR Library");
            _drawFooter("", "--", "Cancel");
            hp::drawHourglassScreen(lcd, clipped(_libraryTitle).c_str(), millis() / 8);
            break;
        case Scene::Learn: {
            hp::drawHeader(
                lcd, _powerLearning ? (_powerHaveOn ? "Learn Power: OFF" : "Learn Power: ON") : "Learn Signal",
                "RX", hp::COL_WARN);
            _drawFooter(_powerLearning ? "R:Decode" : "L:Mode R:Decode", _easy && !_powerLearning ? "Skip" : "",
                        "Back");
            lcd.setTextColor(hp::COL_FG, hp::COL_BG);
            lcd.setCursor(68, 34); lcd.print("Point remote at IR port");
            const char* prompt = _powerLearning ? (_powerHaveOn ? "Turn the device OFF" : "Turn the device ON")
                                                : "and press a button";
            lcd.setCursor((hp::W - int(strlen(prompt)) * 8) / 2, 54);
            lcd.print(prompt);
            drawLearnIllustration(lcd, 70, 78);
            lcd.setTextColor(hp::COL_ACCENT, hp::COL_BG);
            const char* waiting = _easy && !_powerLearning ? EasyNames[_easyIndex] : "Waiting for signal...";
            lcd.setCursor((hp::W - int(strlen(waiting)) * 8) / 2, 148); lcd.print(waiting);
            const char* labels[] = {"Mode", "Decoding"};
            const char* values[] = {_powerLearning ? "Power pair"
                                    : _easy        ? "Easy"
                                                   : "Manual",
                                    decodeName(_decodeMode)};
            for (int row = 0; row < 2; ++row) {
                lcd.setTextColor(hp::COL_DIM, hp::COL_BG);
                lcd.setCursor(12, 174 + row * 20); lcd.print(labels[row]);
                lcd.setTextColor(hp::COL_ACCENT, hp::COL_BG);
                lcd.setCursor(120, 174 + row * 20); lcd.print(": "); lcd.print(values[row]);
            }
            break;
        }
        case Scene::Result: {
            hp::drawHeader(lcd,
                           _powerLearning ? (_powerHaveOn ? "OFF Received" : "ON Received") : "Signal Received",
                           _drawnTxBusy ? "TX" : "OK", hp::COL_WARN);
            _drawFooter(_powerLearning && !_powerHaveOn ? "L:Retry R:Next" : "L:Retry R:Save", "Send", "Back");
            char text[64];
            hp::drawStat(lcd, 0, "Protocol", protocolName(_learned), hp::COL_FG);
            if (_learned.raw) {
                snprintf(text, sizeof(text), "%u", unsigned(_learned.timings.size())); hp::drawStat(lcd, 1, "Samples", text);
                snprintf(text, sizeof(text), "%lu Hz", static_cast<unsigned long>(_learned.frequency)); hp::drawStat(lcd, 2, "Carrier", text);
                snprintf(text, sizeof(text), "%.0f%%", double(_learned.duty * 100)); hp::drawStat(lcd, 3, "Duty", text);
            } else if (!_learned.legacyProtocol.empty()) {
                if (_learned.legacyState.empty()) {
                    snprintf(text, sizeof(text), "0x%llX",
                             static_cast<unsigned long long>(_learned.legacyValue));
                    hp::drawStat(lcd, 1, "Code", text);
                } else {
                    snprintf(text, sizeof(text), "%u bytes", unsigned(_learned.legacyState.size()));
                    hp::drawStat(lcd, 1, "State", text);
                }
                snprintf(text, sizeof(text), "%u", unsigned(_learned.legacyBits));
                hp::drawStat(lcd, 2, "Bits", text);
            } else {
                snprintf(text, sizeof(text), "0x%08lX", static_cast<unsigned long>(_learned.address)); hp::drawStat(lcd, 1, "Address", text);
                snprintf(text, sizeof(text), "0x%08lX", static_cast<unsigned long>(_learned.command)); hp::drawStat(lcd, 2, "Command", text);
            }
            lcd.setTextColor(hp::COL_ACCENT, hp::COL_BG);
            lcd.setCursor(12, 130);
            if (!_savedSearch.matches.empty()) {
                const auto& match = _savedSearch.matches.front();
                lcd.print(clipped(String("Remote: ") + match.remote.c_str(), 35));
                lcd.setCursor(12, 150);
                lcd.print(clipped(String("Button: ") + match.button.c_str(), 35));
            } else {
                lcd.print(_savedCheckUnavailable      ? "Insert SD to save"
                          : _savedSearch.running()    ? "Checking saved remotes..."
                          : _savedSearch.incomplete() ? "Saved check incomplete"
                                                      : "No exact match on SD");
            }
            lcd.setTextColor(hp::COL_FG, hp::COL_BG);
            lcd.setCursor(12, 174);
            lcd.print(_powerLearning
                          ? (_powerHaveOn ? "Right: Save ON and OFF together" : "Right: Keep ON and learn OFF")
                          : "Hold A to repeat");
            if (!_savedSearch.matches.empty()) {
                lcd.setCursor(12, 194);
                lcd.print("Down: View saved matches");
            }
            break;
        }
        case Scene::Discard:
            hp::drawHeader(lcd, _discardRetry ? "Retry Reading?" : "Exit Learning?");
            hp::drawDialog(lcd, "Unsaved signal will be lost", "[A] Discard     [B] Stay");
            _drawFooter("", "Discard", "Stay");
            break;
        case Scene::Delete:
            hp::drawHeader(lcd, _deleteRemote ? (_deleteFolder ? "Delete Folder?" : "Delete Remote?") : "Delete Button?");
            hp::drawDialog(lcd, "Confirm deletion", clipped(_deleteRemote ? _deletePath : String(_signals[_editIndex].name.c_str())).c_str());
            _drawFooter("", "Delete", "Cancel");
            break;
        case Scene::Panel: {
            const auto& category = meow_ir::Categories[_category];
            hp::drawHeader(lcd, category.title, "SD");
            _drawFooter("^v<> Select", "Scan", "Back");
            const int rows = (category.count + 1) / 2, gap = 6;
            const int height = (hp::CON_H - 12 - (rows - 1) * gap) / rows;
            for (int i = 0; i < category.count; ++i)
                _drawButton(8 + (i % 2) * 155, hp::CON_Y0 + 6 + (i / 2) * (height + gap),
                    149, height, category.actions[i], i == _selected);
            break;
        }
        case Scene::Scan: {
            hp::drawHeader(lcd, "Universal Scan", _scan.paused ? "PAUSED" : "TX", hp::COL_WARN);
            _drawFooter(_scan.paused ? "[<>]Select" : "", _scan.paused ? "Send" : "Pause", "Stop");
            hp::drawStat(lcd, 0, "Action", _scanName.c_str());
            char text[48];
            const size_t current = std::min(_scan.index + 1, _scan.total);
            snprintf(text, sizeof(text), "%u / %u", unsigned(current), unsigned(_scan.total));
            hp::drawStat(lcd, 1, "Signal", text, hp::COL_ACCENT);
            hp::drawStat(lcd, 2, "State", _scan.paused ? "Paused / manual test" : "Scanning library");
            hp::drawProgress(lcd, 12, 126, 296, _scan.total ? float(current) / _scan.total : 0.0f, hp::COL_FG);
            if (_scan.paused) {
                lcd.setCursor(12, 150);
                lcd.print("Left/Right: Select   A: Test");
                lcd.setCursor(12, 171);
                lcd.print(_drawnTxBusy     ? "Sending..."
                          : _scan.verified ? "Down: Save working signal"
                                           : "Test before saving");
                lcd.setCursor(12, 192);
                lcd.print(_scan.verified && current == _scan.total ? "Up: Restart scanning"
                                                                   : "Up: Resume scanning");
            }
            break;
        }
        case Scene::Message:
            hp::drawHeader(lcd, clipped(_messageTitle, 26).c_str());
            _drawFooter("", "OK", "Back");
            lcd.setTextColor(hp::COL_ACCENT, hp::COL_BG);
            for (size_t offset = 0, row = 0; offset < _messageDetail.length() && row < 7; offset += 36, ++row) {
                lcd.setCursor(12, 44 + row * 22); lcd.print(_messageDetail.substring(offset, offset + 36));
            }
            break;
    }
}
} // namespace MOONCAKE::APPS
