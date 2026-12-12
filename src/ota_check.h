// Scheduling and remembered availability; callers serialize access across tasks.
#pragma once
#include "ota_image.h"
#include <cstdint>

namespace ota_check {
constexpr uint32_t initial_delay_ms = 30000;
constexpr uint32_t success_interval_ms = 60 * 60 * 1000;
constexpr uint32_t retry_interval_ms = 5 * 60 * 1000;

class Monitor {
public:
    bool due(uint32_t now, bool online, bool idle) {
        if (!online) { _online = false; return false; }
        if (!_online) { _online = true; _onlineAt = now; }
        if (!idle || uint32_t(now - _onlineAt) < initial_delay_ms) return false;
        return !_attempted || uint32_t(now - _finishedAt) >= _interval;
    }
    void complete(uint32_t now, const char* candidate, const char* current) {
        unsigned a[3], b[3];
        const bool valid = ota_image::version(candidate, a) && std::strlen(candidate) < sizeof(_newVersion)
            && ota_image::version(current, b);
        _attempted = true;
        _finishedAt = now;
        _interval = valid ? success_interval_ms : retry_interval_ms;
        // A failed request does not erase knowledge of a previously verified update.
        if (valid) {
            if (ota_image::newer(candidate, current)) std::strcpy(_newVersion, candidate);
            else _newVersion[0] = 0;
        }
    }
    bool available() const { return _newVersion[0] != 0; }
    const char* newVersion() const { return _newVersion; }

private:
    bool _online = false;
    bool _attempted = false;
    char _newVersion[16] = {};
    uint32_t _onlineAt = 0;
    uint32_t _finishedAt = 0;
    uint32_t _interval = retry_interval_ms;
};
} // namespace ota_check
