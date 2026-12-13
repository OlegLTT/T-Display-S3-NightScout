#include "glucose_display.h"
#include "nightscout_alarm_state.h"
#include <cstdio>
#include <cstring>
#include <limits>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
int main() {
    using glucose_display::server_mmol;
    const float missing = std::numeric_limits<float>::quiet_NaN();
    char text[24];
    // Native sensor mmol survives the server's mg/dL rounding.
    const float raw = ns_alarm::mgdl_to_mmol(84);
    std::snprintf(text, sizeof(text), "%.1f", raw);
    CHECK(std::strcmp(text, "4.7") == 0);
    std::snprintf(text, sizeof(text), "%.1f", server_mmol(4.64, 84));
    CHECK(std::strcmp(text, "4.6") == 0);
    // Nightscout rounds positive exact ties upwards, unlike printf's even tie.
    std::snprintf(text, sizeof(text), "%.1f", server_mmol(4.25, 77));
    CHECK(std::strcmp(text, "4.3") == 0);
    std::snprintf(text, sizeof(text), "%.1f", server_mmol(4.35, 79));
    CHECK(std::strcmp(text, "4.4") == 0);
    CHECK(server_mmol(8.1f, 145) == 8.1f);
    CHECK(server_mmol(4.6f, missing) == 4.6f);
    CHECK(!std::isfinite(server_mmol(84, 84))); // mg/dL server: use normalized fallback.
    CHECK(!std::isfinite(server_mmol(missing, 84)));
    CHECK(!std::isfinite(server_mmol(0, 84)));
    CHECK(!std::isfinite(server_mmol(-1, 84)));
    CHECK(!std::isfinite(server_mmol(std::numeric_limits<float>::infinity(), 84)));
    std::puts("PASS: native Nightscout glucose, server rounding, mg/dL detection and missing/invalid fallbacks");
}
