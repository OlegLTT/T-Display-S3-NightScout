#include "network_gate.h"
#include <freertos/FreeRTOS.h>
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
}
