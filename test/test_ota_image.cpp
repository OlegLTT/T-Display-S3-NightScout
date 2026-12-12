#include "ota_image.h"
#include <cstdio>
#define CHECK(expression) do { if (!(expression)) { std::printf("FAIL line %d: %s\n", __LINE__, #expression); return 1; } } while (0)

int main() {
    uint8_t bytes[ota_image::prefix_size] = {};
    bytes[0] = 0xE9; bytes[1] = 4; bytes[12] = 9; bytes[23] = 1;
    bytes[32] = 0x32; bytes[33] = 0x54; bytes[34] = 0xCD; bytes[35] = 0xAB;
    ota_image::Descriptor identity = {"NSMONITOR-OTA1", "tdisplay", "1.1.0", {}};
    auto apply = [&] { std::memcpy(bytes + ota_image::descriptor_offset, &identity, sizeof(identity)); };
    apply();
    CHECK(ota_image::header(bytes, sizeof(bytes), "tdisplay", 9, "1.1.0"));
    CHECK(!ota_image::header(bytes, sizeof(bytes), "cores3", 9)); // Same silicon, different board.
    CHECK(!ota_image::header(bytes, sizeof(bytes), "tdisplay", 0));
    CHECK(!ota_image::header(bytes, sizeof(bytes), "tdisplay", 9, "1.2.0"));
    for (size_t size = 0; size < sizeof(bytes); ++size)
        CHECK(!ota_image::header(bytes, size, "tdisplay", 9));
    const unsigned positions[] = {0, 12, 23, 32};
    for (unsigned index : positions) {
        bytes[index] ^= 1;
        CHECK(!ota_image::header(bytes, sizeof(bytes), "tdisplay", 9));
        bytes[index] ^= 1;
    }
    std::memset(identity.board, 'a', sizeof(identity.board)); apply();
    CHECK(!ota_image::header(bytes, sizeof(bytes), "tdisplay", 9));
    std::strcpy(identity.board, "tdisplay");
    std::memset(identity.version, '1', sizeof(identity.version)); apply();
    CHECK(!ota_image::header(bytes, sizeof(bytes), "tdisplay", 9));
    std::strcpy(identity.version, "1"); apply();
    CHECK(!ota_image::header(bytes, sizeof(bytes), "tdisplay", 9));
    const ota_image::Descriptor basicIdentity = {"NSMONITOR-OTA1", "m5stack", "1.1.0", {}};
    identity = basicIdentity; apply(); bytes[12] = 0;
    CHECK(ota_image::header(bytes, sizeof(bytes), "m5stack", 0));
    std::memset(bytes, 0xFF, sizeof(bytes));
    CHECK(!ota_image::header(bytes, sizeof(bytes), "m5stack", 0)); // Merged full image.

    unsigned parts[3];
    const char* invalidVersions[] = {"", "1", "1.2", "1.2.3.4", "-1.0.0", "1.2.x", "1.2.3x", "100000.1.0"};
    for (const char* invalid : invalidVersions)
        CHECK(!ota_image::version(invalid, parts));
    CHECK(ota_image::newer("1.10.0", "1.9.9"));
    CHECK(!ota_image::newer("1.1.0", "1.1.0"));
    CHECK(!ota_image::newer("1.0.4", "1.1.0"));
    CHECK(ota_image::image_size(1966080, 1966080));
    CHECK(!ota_image::image_size(1966081, 1966080));
    CHECK(!ota_image::image_size(10, 1966080));
    CHECK(ota_image::sha256("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    CHECK(!ota_image::sha256("0123"));
    CHECK(!ota_image::sha256("x123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    CHECK(ota_image::token("0123456789abcdef0123456789abcdef", "0123456789abcdef0123456789abcdef"));
    CHECK(!ota_image::token("0123456789abcdef0123456789abcdef", "0123456789abcdef0123456789abcdee"));
    CHECK(!ota_image::token("", ""));
    std::puts("PASS: OTA board/chip/version identity, truncated/full images, size, checksum and session token");
}
