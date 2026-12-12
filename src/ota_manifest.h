// Keep HTTP byte-count validation separate from the strict JSON parser's document span.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ota_manifest {
struct Document {
    const char* data = nullptr;
    size_t size = 0;
    explicit operator bool() const { return data && size; }
};
inline bool whitespace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline Document document(const char* body, size_t size) {
    if (!body) return {};
    size_t first = 0, last = size;
    while (first < last && whitespace(body[first])) ++first;
    if (last - first >= 3 && uint8_t(body[first]) == 0xEF
        && uint8_t(body[first + 1]) == 0xBB && uint8_t(body[first + 2]) == 0xBF) first += 3;
    while (first < last && whitespace(body[first])) ++first;
    while (last > first && whitespace(body[last - 1])) --last;
    if (last - first < 2 || body[first] != '{' || body[last - 1] != '}') return {};
    Document result;
    result.data = body + first;
    result.size = last - first;
    return result;
}
} // namespace ota_manifest
