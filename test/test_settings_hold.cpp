#include "settings_hold.h"
#include <cstdio>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
int main() {
    using namespace settings_hold;
    Button b;
    CHECK(b.tick(0, true, false) == Action::None);
    CHECK(b.tick(7000, true, false) == Action::None); // Opening hold is consumed.
    CHECK(b.tick(7100, false, false) == Action::None);
    CHECK(b.tick(7200, true, false) == Action::None);
    CHECK(b.tick(13199, true, false) == Action::None);
    CHECK(b.tick(13200, true, false) == Action::Update);
    CHECK(b.tick(15000, true, false) == Action::None);
    CHECK(b.tick(15100, false, false) == Action::None); // No reboot on release after update.
    CHECK(b.tick(16000, true, false) == Action::None);
    CHECK(b.tick(16500, false, false) == Action::Exit);
    CHECK(b.tick(17000, false, false) == Action::None);
    CHECK(b.tick(18000, true, false) == Action::None);
    CHECK(b.tick(20000, true, true) == Action::None);
    CHECK(b.tick(30000, true, false) == Action::None);
    CHECK(b.tick(30100, false, false) == Action::None);
    b.reset();
    const uint32_t start = 0xFFFFF000u;
    CHECK(b.tick(start, false, false) == Action::None);
    CHECK(b.tick(start + 1u, true, false) == Action::None);
    CHECK(b.tick(start + 6000u, true, false) == Action::None);
    CHECK(b.tick(start + 6001u, true, false) == Action::Update);
    std::puts("PASS: six-second hold, opening press, short exit, busy guard, single trigger and rollover");
}
