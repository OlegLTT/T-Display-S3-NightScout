#pragma once
#include <ctime>
#include <cstdint>
#include <cstring>
// The UI/log-buffer host test runs on one thread; ESP32 builds use FreeRTOS.
using portMUX_TYPE = int;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) ((void)(lock))
#define portEXIT_CRITICAL(lock) ((void)(lock))
class String {
public:
    const char* c_str() const { return ""; }
};
inline size_t strlcpy(char* dst, const char* src, size_t size) {
    const size_t length = std::strlen(src);
    if (size) {
        const size_t count = length < size - 1 ? length : size - 1;
        std::memcpy(dst, src, count); dst[count] = 0;
    }
    return length;
}
uint32_t millis();
bool getLocalTime(tm* info, uint32_t timeout_ms = 5000);
