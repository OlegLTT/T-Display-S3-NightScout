#pragma once
#include <cstdint>
// Non-blocking policy; the platform adapter serializes access across tasks.
namespace network_access {
enum class Owner { None, Nightscout, Firmware };
class Gate {
public:
    void requestFirmware() { _waiting = true; }
    void cancelFirmware() { _waiting = false; }
    bool acquire(Owner owner) {
        if (owner == Owner::None || _owner != Owner::None
            || (owner == Owner::Nightscout && _waiting)) return false;
        _owner = owner;
        if (owner == Owner::Firmware) _waiting = false;
        return true;
    }
    void release(Owner owner) { if (_owner == owner) _owner = Owner::None; }
private:
    Owner _owner = Owner::None;
    bool _waiting = false;
};
bool tryAcquire(Owner owner);
void release(Owner owner);
class FirmwareLease {
public:
    explicit FirmwareLease(uint32_t timeout_ms = 30000);
    ~FirmwareLease();
    explicit operator bool() const { return _held; }
    FirmwareLease(const FirmwareLease&) = delete;
    FirmwareLease& operator=(const FirmwareLease&) = delete;
private:
    bool _held = false;
};
}
