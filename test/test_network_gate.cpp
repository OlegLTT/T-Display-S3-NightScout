#include "network_gate.h"
#include <cstdio>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
int main() {
    using namespace network_access;
    Gate gate;
    CHECK(!gate.acquire(Owner::None));
    CHECK(gate.acquire(Owner::Nightscout));
    CHECK(!gate.acquire(Owner::Nightscout));
    gate.requestFirmware();
    CHECK(!gate.acquire(Owner::Firmware));
    gate.release(Owner::Firmware); // Wrong owner cannot free a live connection.
    CHECK(!gate.acquire(Owner::Firmware));
    gate.release(Owner::Nightscout);
    CHECK(!gate.acquire(Owner::Nightscout)); // Waiting firmware has priority.
    CHECK(gate.acquire(Owner::Firmware));
    CHECK(!gate.acquire(Owner::Nightscout));
    CHECK(!gate.acquire(Owner::Firmware));
    gate.release(Owner::Firmware);
    CHECK(gate.acquire(Owner::Nightscout));
    gate.requestFirmware(); gate.cancelFirmware(); // A timeout does not disturb the owner.
    CHECK(!gate.acquire(Owner::Firmware));
    gate.release(Owner::Nightscout);
    CHECK(gate.acquire(Owner::Nightscout));
    gate.release(Owner::Nightscout);
    CHECK(gate.acquire(Owner::Firmware));
    gate.release(Owner::Firmware);
    CHECK(gate.acquire(Owner::Nightscout));
    std::puts("PASS: exclusive network use, firmware priority, timeout cancellation and ownership");
}
