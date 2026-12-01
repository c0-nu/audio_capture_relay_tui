#include "domain/pan_scope.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace acr {

    namespace {

        // -1〜+1 を 0〜dots-1 のドット位置へ。
        int to_dot(float v, int dots) {
            v = std::clamp(v, -1.0f, 1.0f);
            return static_cast<int>(std::lround((v + 1.0f) * 0.5f * static_cast<float>(dots - 1)));
        }

        float frame_level(const StereoFrame& f) { return std::max(std::abs(f.l), std::abs(f.r)); }

    } // namespace

    std::optional<float> pan_position(const StereoFrame& f) {
        const float l = std::abs(f.l);
        const float r = std::abs(f.r);
        if (std::max(l, r) < PAN_SILENCE) return std::nullopt; // 無音を左端と読まない
        // 0(左だけ)〜 π/2(右だけ)。中央(L = R)が π/4。
        const float angle = std::atan2(r, l);
        return angle / (std::numbers::pi_v<float> / 4.0f) - 1.0f;
    }

    std::optional<PlotPoint> pan_point(const StereoFrame& f) {
        const auto x = pan_position(f);
        if (!x) return std::nullopt;
        return PlotPoint{*x, (f.l + f.r) * 0.5f};
    }

    float pan_peak(const std::vector<StereoFrame>& frames) {
        const std::size_t n = std::min(frames.size(), PAN_SCOPE_FRAMES);
        float peak = 0.0f;
        for (std::size_t i = frames.size() - n; i < frames.size(); ++i) {
            peak = std::max(peak, std::abs((frames[i].l + frames[i].r) * 0.5f));
        }
        return peak;
    }

    void render_braille_pan(const std::vector<StereoFrame>& frames, int cols, int rows, float gain, BrailleBuffer& out) {
        braille_begin(out, cols, rows);
        if (cols <= 0 || rows <= 0) return;

        const int width = cols * 2;
        const int height = rows * 4;
        const std::size_t n = std::min(frames.size(), PAN_SCOPE_FRAMES);
        const std::size_t first = frames.size() - n;
        float level = 0.0f;
        for (std::size_t i = first; i < frames.size(); ++i) level = std::max(level, frame_level(frames[i]));
        const float floor = level * PAN_RELATIVE_FLOOR;

        for (std::size_t i = first; i < frames.size(); ++i) {
            if (frame_level(frames[i]) < floor) continue;
            const auto p = pan_point(frames[i]);
            if (!p) continue;
            braille_plot(out, cols, rows, to_dot(p->x, width), height - 1 - to_dot(p->y * gain, height)); // y は上向き
        }

        braille_finish(out, cols, rows);
    }

    std::string pan_axis(int cols) {
        if (cols <= 0) return {};
        std::string line(static_cast<std::size_t>(cols), ' ');
        // 点の位置と同じ写し方で、中央(x = 0)のドットがあるセルに C を置く。
        const int center = to_dot(0.0f, cols * 2) / 2;
        line[static_cast<std::size_t>(center)] = 'C';
        if (cols >= 3) {
            line.front() = 'L';
            line.back() = 'R';
        }
        return line;
    }

} // namespace acr
