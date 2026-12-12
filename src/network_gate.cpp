#include "network_gate.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
namespace network_access {
namespace {
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Gate gate;
}
bool tryAcquire(Owner owner) {
    portENTER_CRITICAL(&lock);
    const bool held = gate.acquire(owner);
    portEXIT_CRITICAL(&lock);
    return held;
}
void release(Owner owner) {
    portENTER_CRITICAL(&lock); gate.release(owner); portEXIT_CRITICAL(&lock);
}
FirmwareLease::FirmwareLease(uint32_t timeout_ms) {
    portENTER_CRITICAL(&lock); gate.requestFirmware(); portEXIT_CRITICAL(&lock);
    const uint32_t started = millis();
    do {
        if (tryAcquire(Owner::Firmware)) { _held = true; return; }
        vTaskDelay(pdMS_TO_TICKS(5));
    } while (uint32_t(millis() - started) < timeout_ms);
    portENTER_CRITICAL(&lock); gate.cancelFirmware(); portEXIT_CRITICAL(&lock);
}
FirmwareLease::~FirmwareLease() { if (_held) release(Owner::Firmware); }
}
