#include "settings_hold.h"
#include <cstdio>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
int main() {
    using namespace settings_hold;
    Button b;
    for (unsigned i = 0; i < 10000; ++i) CHECK(b.tick(true) == Action::None);
    CHECK(b.tick(false) == Action::None); // Opening hold is consumed.
    CHECK(b.tick(true) == Action::None);
    for (unsigned i = 0; i < 10000; ++i) CHECK(b.tick(true) == Action::None);
    CHECK(b.tick(false) == Action::Exit); // Long and short presses only exit on release.
    CHECK(b.tick(false) == Action::None);
    CHECK(b.tick(true) == Action::None);
    CHECK(b.tick(false) == Action::Exit);
    CHECK(b.tick(true) == Action::None);
    b.reset(); // Alarm consumed this press.
    CHECK(b.tick(true) == Action::None);
    CHECK(b.tick(false) == Action::None);
    CHECK(b.tick(true) == Action::None);
    CHECK(b.tick(false) == Action::Exit);
    std::puts("PASS: opening hold, exit on release and alarm-consumed press");
}
