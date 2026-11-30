#include "domain/meter_display.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace acr {

    float amplitude_to_db(float amplitude) {
        if (!(amplitude > 0.0f)) return -std::numeric_limits<float>::infinity();
        return 20.0f * std::log10(amplitude);
    }

    float meter_fraction(float amplitude) {
        const float db = amplitude_to_db(amplitude);
        if (std::isinf(db)) return 0.0f;
        return std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0f, 1.0f);
    }

    std::string level_bar(float rms, float peak, int width) {
        if (width <= 0) return {};

        const int rms_cells = static_cast<int>(std::lround(meter_fraction(rms) * static_cast<float>(width)));
        // peak は定義上 rms 以上だが、別々に読んだ atomic なので逆転し得る。塗りが崩れないよう揃える。
        const int peak_cells = std::max(rms_cells,
                                        static_cast<int>(std::lround(meter_fraction(peak) * static_cast<float>(width))));

        std::string out;
        out.reserve(static_cast<std::size_t>(width) * 3);
        for (int i = 0; i < width; ++i) {
            if (i < rms_cells) out += "█";       // █
            else if (i < peak_cells) out += "▒"; // ▒
            else out += "·";                     // ·
        }
        return out;
    }

    std::string format_db(float amplitude) {
        const float db = amplitude_to_db(amplitude);
        if (std::isinf(db)) return "-inf";
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%.1fdB", static_cast<double>(std::max(db, -99.9f)));
        return buf;
    }

    LevelZone level_zone(float peak) {
        const float db = amplitude_to_db(peak);
        if (db >= -1.0f) return LevelZone::Clip;
        if (db >= -6.0f) return LevelZone::Hot;
        return LevelZone::Normal;
    }

} // namespace acr
