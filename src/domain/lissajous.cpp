#include "domain/lissajous.h"

#include <algorithm>
#include <cmath>

namespace acr {

    const char* lissajous_mode_label(LissajousMode mode) {
        return mode == LissajousMode::MidSide ? "x=side y=mid" : "x=L y=R";
    }

    PlotPoint lissajous_point(const StereoFrame& f, LissajousMode mode) {
        if (mode == LissajousMode::MidSide) {
            // 45° 回してから 1/√2 倍したもの。L/R が ±1 に収まっていれば ±1 に収まる。
            // 横は R-L。左に寄った音が左へ傾く(ゴニオメーターの慣例。L-R にすると左右が逆に見える)。
            return {(f.r - f.l) * 0.5f, (f.l + f.r) * 0.5f};
        }
        return {f.l, f.r};
    }

    float lissajous_peak(const std::vector<StereoFrame>& frames, LissajousMode mode) {
        const std::size_t n = std::min(frames.size(), LISSAJOUS_FRAMES);
        float peak = 0.0f;
        for (std::size_t i = frames.size() - n; i < frames.size(); ++i) {
            const PlotPoint p = lissajous_point(frames[i], mode);
            peak = std::max({peak, std::abs(p.x), std::abs(p.y)});
        }
        return peak;
    }

    void render_braille_lissajous(const std::vector<StereoFrame>& frames,
                                  int cols,
                                  int rows,
                                  LissajousMode mode,
                                  float gain,
                                  BrailleBuffer& out) {
        braille_begin(out, cols, rows);
        if (cols <= 0 || rows <= 0) return;

        const int side = std::min(cols * 2, rows * 4); // 正方形の一辺(ドット)
        const int left = (cols * 2 - side) / 2;
        const int top = (rows * 4 - side) / 2;

        auto to_dot = [&](float v) {
            v = std::clamp(v * gain, -1.0f, 1.0f);
            return static_cast<int>(std::lround((v + 1.0f) * 0.5f * static_cast<float>(side - 1)));
        };

        const std::size_t n = std::min(frames.size(), LISSAJOUS_FRAMES);
        for (std::size_t i = frames.size() - n; i < frames.size(); ++i) {
            const PlotPoint p = lissajous_point(frames[i], mode);
            braille_plot(out, cols, rows, left + to_dot(p.x), top + (side - 1 - to_dot(p.y))); // y は上向き
        }

        braille_finish(out, cols, rows);
    }

} // namespace acr
