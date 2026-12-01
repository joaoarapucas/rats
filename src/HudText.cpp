#include "HudText.h"

#include <cmath>
#include <cstdio>

namespace hud {

std::string FormatTimer(float seconds)
{
    constexpr long MAX_CENTIS = 99L * 60L * 100L + 59L * 100L + 99L;
    long centis = 0;
    if (std::isfinite(seconds) && seconds > 0.0f) {
        // double evita perder centésimos em tempos longos; floor trunca
        double c = std::floor(static_cast<double>(seconds) * 100.0 + 1e-6);
        centis = (c >= static_cast<double>(MAX_CENTIS)) ? MAX_CENTIS : static_cast<long>(c);
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%02ld:%02ld.%02ld", centis / 6000, (centis / 100) % 60, centis % 100);
    return buffer;
}

} // namespace hud
