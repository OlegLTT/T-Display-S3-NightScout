#pragma once
namespace settings_hold {
enum class Action { None, Exit };
// Consume the opening hold; a subsequent press exits only after release.
class Button {
public:
    void reset() { _armed = _down = false; }
    Action tick(bool pressed) {
        if (!_armed) { if (!pressed) _armed = true; return Action::None; }
        if (pressed) _down = true;
        else if (_down) { _down = false; return Action::Exit; }
        return Action::None;
    }
private:
    bool _armed = false, _down = false;
};
}
