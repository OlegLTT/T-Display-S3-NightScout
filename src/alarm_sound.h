// Общие звуковые шаблоны для внешнего зуммера и встроенных динамиков.
#pragma once

#include "app_constants.h"
#include <cstdint>

namespace alarm_sound {
enum class Pattern : uint8_t { MissingData, HighGlucose, LowGlucose };

constexpr bool is_glucose(Pattern pattern) {
    return pattern != Pattern::MissingData;
}

constexpr uint8_t beep_count(Pattern pattern) {
    return pattern == Pattern::LowGlucose ? app_constants::alarm_low_beep_count
        : pattern == Pattern::HighGlucose ? app_constants::alarm_high_beep_count
        : app_constants::alarm_missing_beep_count;
}
} // namespace alarm_sound
