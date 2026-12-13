#pragma once
#include <cmath>

namespace glucose_display {
// Nightscout may preserve a sensor's native mmol value in scaled instead of
// converting its rounded mg/dL value back. Keep the server's display rounding.
inline float server_mmol(double scaled, double mgdl) {
    if (!std::isfinite(scaled) || scaled <= 0) return NAN;
    // On a mg/dL-configured server scaled is the unconverted mgdl value.
    // Use the existing normalized mmol value in that case.
    if (std::isfinite(mgdl) && mgdl > 0 && scaled == mgdl) return NAN;
    const float value = float(std::floor(scaled * 10.0 + 0.5) / 10.0);
    return std::isfinite(value) ? value : NAN;
}
}
