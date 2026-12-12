#pragma once
#include <cstdint>
namespace settings_hold {
enum class Action { None, Exit, Update };
constexpr uint32_t update_ms = 6000;
class Button {
public:
    void reset() { _armed = _down = _fired = false; }
    Action tick(uint32_t now, bool pressed, bool busy) {
        if (busy) { reset(); return Action::None; }
        if (!_armed) { if (!pressed) _armed = true; return Action::None; }
        if (pressed) {
            if (!_down) { _down = true; _at = now; _fired = false; }
            if (!_fired && uint32_t(now - _at) >= update_ms) {
                _fired = true; return Action::Update;
            }
        } else if (_down) {
            _down = false;
            return _fired ? Action::None : Action::Exit;
        }
        return Action::None;
    }
private:
    bool _armed = false, _down = false, _fired = false;
    uint32_t _at = 0;
};
}
