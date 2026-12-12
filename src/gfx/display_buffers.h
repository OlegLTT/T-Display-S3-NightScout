#pragma once
#include <cstddef>

namespace gfx {
namespace display_buffers {
#if defined(BOARD_M5STACK)
// M5Stack flush waits for DMA completion; one small buffer is sufficient.
constexpr size_t lines = 8;
constexpr bool double_buffered = false;
#else
constexpr size_t lines = 16;
constexpr bool double_buffered = true;
#endif
constexpr size_t count = double_buffered ? 2 : 1;
}
}
