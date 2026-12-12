#include "ota_check.h"
#include <cstdio>
#define CHECK(expression) do { if (!(expression)) { std::printf("FAIL line %d: %s\n", __LINE__, #expression); return 1; } } while (0)

int main() {
    ota_check::Monitor monitor;
    CHECK(!monitor.available());
    CHECK(!*monitor.newVersion());
    CHECK(!monitor.due(0, false, true));
    CHECK(!monitor.due(1000, true, true));
    CHECK(!monitor.due(30999, true, true));
    CHECK(!monitor.due(31000, true, false)); // Nightscout/user update has priority.
    CHECK(monitor.due(31000, true, true));
    monitor.complete(31000, nullptr, "1.1.2");
    CHECK(!monitor.available());
    CHECK(!monitor.due(330999, true, true));
    CHECK(monitor.due(331000, true, true)); // Retry failed HTTPS/JSON after five minutes.
    monitor.complete(331000, "1.1.3", "1.1.2");
    CHECK(monitor.available());
    CHECK(std::strcmp(monitor.newVersion(), "1.1.3") == 0);
    CHECK(!monitor.due(3930999, true, true));
    CHECK(monitor.due(3931000, true, true)); // Valid manifests are checked hourly.
    monitor.complete(3931000, nullptr, "1.1.2");
    CHECK(monitor.available()); // Losing the network must not erase the notice.
    CHECK(std::strcmp(monitor.newVersion(), "1.1.3") == 0);
    monitor.complete(3932000, "bad-json-version", "1.1.2");
    CHECK(monitor.available());
    monitor.complete(3933000, "1.1.2", "1.1.2");
    CHECK(!monitor.available());
    CHECK(!*monitor.newVersion());
    monitor.complete(3934000, "1.1.1", "1.1.2");
    CHECK(!monitor.available()); // A cached/rolled-back older release is not an update.
    monitor.complete(3935000, "1.10.0", "1.9.9");
    CHECK(monitor.available());
    monitor.complete(3936000, "1.1.3", "invalid-current");
    CHECK(monitor.available());
    CHECK(std::strcmp(monitor.newVersion(), "1.10.0") == 0);
    monitor.complete(3937000, "12345.12345.12345", "1.1.2");
    CHECK(std::strcmp(monitor.newVersion(), "1.10.0") == 0);
    monitor.complete(3938000, "1.1.4", "1.1.2");
    CHECK(std::strcmp(monitor.newVersion(), "1.1.4") == 0);

    ota_check::Monitor reconnect;
    CHECK(!reconnect.due(100, true, true));
    CHECK(!reconnect.due(20000, false, true));
    CHECK(!reconnect.due(40000, true, true));
    CHECK(!reconnect.due(69999, true, true));
    CHECK(reconnect.due(70000, true, true));

    ota_check::Monitor rollover;
    const uint32_t start = 0xFFFFF000u;
    CHECK(!rollover.due(start, true, true));
    CHECK(!rollover.due(uint32_t(start + 29999u), true, true));
    CHECK(rollover.due(uint32_t(start + 30000u), true, true));
    rollover.complete(uint32_t(start + 30000u), "1.1.2", "1.1.2");
    CHECK(!rollover.due(uint32_t(start + 3629999u), true, true));
    CHECK(rollover.due(uint32_t(start + 3630000u), true, true));
    std::puts("PASS: update availability, failed checks, hourly/retry delays, reconnects and millis rollover");
}
