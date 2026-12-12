// Fixed image identity after esp_app_desc_t; shared by every OTA transport.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ota_image {
constexpr size_t descriptor_offset = 24 + 8 + 256;
constexpr char magic[16] = "NSMONITOR-OTA1";
struct Descriptor {
    char magic[16];
    char board[16];
    char version[16];
    uint8_t reserved[16];
};
static_assert(sizeof(Descriptor) == 64, "Stable OTA image identity size");
constexpr size_t prefix_size = descriptor_offset + sizeof(Descriptor);

inline bool version(const char* value, unsigned parts[3]) {
    if (!value || !*value) return false;
    for (unsigned part = 0; part < 3; ++part) {
        parts[part] = 0;
        unsigned digits = 0;
        while (*value >= '0' && *value <= '9') {
            if (++digits > 5) return false;
            parts[part] = parts[part] * 10 + unsigned(*value++ - '0');
        }
        if (!digits) return false;
        if (part < 2) { if (*value != '.') return false; ++value; }
        else if (*value != '\0') return false;
    }
    return true;
}
inline bool newer(const char* candidate, const char* current) {
    unsigned a[3], b[3];
    if (!version(candidate, a) || !version(current, b)) return false;
    for (unsigned i = 0; i < 3; ++i) if (a[i] != b[i]) return a[i] > b[i];
    return false;
}
inline bool sha256(const char* value) {
    if (!value || std::strlen(value) != 64) return false;
    for (unsigned i = 0; i < 64; ++i)
        if (!(value[i] >= '0' && value[i] <= '9') && !(value[i] >= 'a' && value[i] <= 'f')) return false;
    return true;
}
inline bool image_size(size_t size, size_t capacity) {
    return size >= prefix_size + 32 && size <= capacity;
}
inline bool token(const char* expected, const char* actual) {
    if (!expected || !actual || std::strlen(expected) != 32 || std::strlen(actual) != 32) return false;
    uint8_t difference = 0;
    for (unsigned i = 0; i < 32; ++i) difference |= expected[i] ^ actual[i];
    return difference == 0;
}
inline bool header(const uint8_t* bytes, size_t length, const char* board, uint16_t chip,
                   const char* expected_version = nullptr) {
    if (length < prefix_size || bytes[0] != 0xE9 || !bytes[1] || bytes[1] > 16
        || (uint16_t(bytes[12]) | (uint16_t(bytes[13]) << 8)) != chip || bytes[23] != 1) return false;
    // esp_app_desc_t magic: reject bootloader/full images before erasing a sector.
    if (bytes[32] != 0x32 || bytes[33] != 0x54 || bytes[34] != 0xCD || bytes[35] != 0xAB) return false;
    Descriptor descriptor;
    std::memcpy(&descriptor, bytes + descriptor_offset, sizeof(descriptor));
    if (std::memcmp(descriptor.magic, magic, sizeof(magic))
        || !std::memchr(descriptor.board, 0, sizeof(descriptor.board))
        || !std::memchr(descriptor.version, 0, sizeof(descriptor.version))
        || std::strcmp(descriptor.board, board)) return false;
    unsigned parts[3];
    return version(descriptor.version, parts)
        && (!expected_version || !std::strcmp(descriptor.version, expected_version));
}
} // namespace ota_image
