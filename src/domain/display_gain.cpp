#include "domain/display_gain.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace acr {

    namespace {
        constexpr float SILENCE_PEAK = 0.001f; // -60dBFS(メーターの下端と同じ)
    } // namespace

    int display_gain_up(int level) {
        return std::min(level + 1, DISPLAY_GAIN_AUTO);
    }

    int display_gain_down(int level) {
        return std::max(level - 1, 0);
    }

    bool display_gain_is_auto(int level) {
        return level >= DISPLAY_GAIN_AUTO;
    }

    float display_gain_fixed(int level) {
        if (level < 0 || level >= DISPLAY_GAIN_FIXED_COUNT) return 1.0f;
        return DISPLAY_GAIN_STEPS[level];
    }

    float wave_peak(const std::vector<WaveBucket>& buckets) {
        float peak = 0.0f;
        for (const auto& b : buckets) {
            peak = std::max({peak, std::abs(b.min), std::abs(b.max)});
        }
        return peak;
    }

    float auto_gain_step(float current, float peak, float dt_seconds) {
        if (peak < SILENCE_PEAK) return current > 0.0f ? current : 1.0f;

        const float target = std::clamp(AUTO_GAIN_TARGET / peak, 1.0f, AUTO_GAIN_MAX);
        if (current <= 0.0f || target <= current) return target;

        const float rise = std::pow(AUTO_GAIN_RISE_PER_SEC, std::max(0.0f, dt_seconds));
        return std::min(target, current * rise);
    }

    std::string display_gain_label(int level, float applied_gain) {
        std::ostringstream s;
        if (display_gain_is_auto(level)) s << "auto ";
        s << "x" << static_cast<int>(std::lround(applied_gain));
        return s.str();
    }

} // namespace acr
