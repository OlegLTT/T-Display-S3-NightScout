#pragma once
#include <cstdint>
// Non-blocking policy; the platform adapter serializes access across tasks.
namespace network_access {
enum class Owner { None, Nightscout };
class Gate {
public:
    bool acquire(Owner owner) {
        if (owner == Owner::None || _owner != Owner::None) return false;
        _owner = owner;
        return true;
    }
    void release(Owner owner) { if (_owner == owner) _owner = Owner::None; }
private:
    Owner _owner = Owner::None;
};
bool tryAcquire(Owner owner);
void release(Owner owner);
}
