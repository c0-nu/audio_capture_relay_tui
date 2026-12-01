#include "domain/pan_scope.h"

#include "domain/text_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace acr {

    namespace {

        constexpr float QUARTER_PI = std::numbers::pi_v<float> / 4.0f;

        // -1〜+1 を 0〜dots-1 のドット位置へ。
        int to_dot(float v, int dots) {
            v = std::clamp(v, -1.0f, 1.0f);
            return static_cast<int>(std::lround((v + 1.0f) * 0.5f * static_cast<float>(dots - 1)));
        }

        // 横位置(-1〜+1)のドットがあるセル。
        int cell_of(float x, int cols) { return to_dot(x, cols * 2) / 2; }

        float frame_level(const StereoFrame& f) { return std::max(std::abs(f.l), std::abs(f.r)); }

        bool silent(const StereoFrame& f) { return frame_level(f) < PAN_SILENCE; }

        // 符号込みの角度を [0, π) に畳む(L, R を両方反転しても同じ向き)。反転したかを返す。
        // 0 = L だけ、π/4 = 同相の中央、π/2 = R だけ、3π/4 = 完全な逆相。
        struct Folded {
            float angle;
            bool flipped;
        };
        Folded fold(const StereoFrame& f) {
            float a = std::atan2(f.r, f.l); // (-π, π]
            bool flipped = false;
            if (a < 0.0f) {
                a += std::numbers::pi_v<float>;
                flipped = true;
            } else if (a >= std::numbers::pi_v<float>) {
                a -= std::numbers::pi_v<float>;
                flipped = true;
            }
            return {a, flipped};
        }

    } // namespace

    const char* pan_mode_label(PanMode mode) {
        return mode == PanMode::Phase ? "inv..L..R..inv y=amp" : "x=L..R y=mono";
    }

    std::optional<float> pan_position(const StereoFrame& f) {
        if (silent(f)) return std::nullopt; // 無音を左端と読まない
        // 0(左だけ)〜 π/2(右だけ)。中央(L = R)が π/4。
        const float angle = std::atan2(std::abs(f.r), std::abs(f.l));
        return angle / QUARTER_PI - 1.0f;
    }

    std::optional<float> phase_position(const StereoFrame& f) {
        if (silent(f)) return std::nullopt;
        const float a = fold(f).angle;
        // [0, 3π/4] は L から R を経て右の逆相へ(-1〜+2)、(3π/4, π) は左の逆相から L へ(-2〜-1)。
        if (a <= 3.0f * QUARTER_PI) return a / QUARTER_PI - 1.0f;
        return a / QUARTER_PI - 5.0f;
    }

    float phase_screen_x(float u) {
        const float inner = 1.0f - 2.0f * PAN_PHASE_ZONE; // L / R の目盛りの位置
        const float mag = std::abs(u);
        const float x = mag <= 1.0f ? mag * inner : inner + (std::min(mag, 2.0f) - 1.0f) * 2.0f * PAN_PHASE_ZONE;
        return u < 0.0f ? -x : x;
    }

    std::optional<PlotPoint> pan_point(const StereoFrame& f, PanMode mode) {
        if (mode == PanMode::Position) {
            const auto x = pan_position(f);
            if (!x) return std::nullopt;
            return PlotPoint{*x, (f.l + f.r) * 0.5f};
        }
        const auto u = phase_position(f);
        if (!u) return std::nullopt;
        // √(L²+R²)/√2。|L|, |R| ≤ 1 なら ±1 に収まり、モノラル(L = R)では (L+R)/2 と同じ。
        const float amp = std::sqrt((f.l * f.l + f.r * f.r) * 0.5f);
        return PlotPoint{phase_screen_x(*u), fold(f).flipped ? -amp : amp};
    }

    float pan_peak(const std::vector<StereoFrame>& frames, PanMode mode) {
        const std::size_t n = std::min(frames.size(), PAN_SCOPE_FRAMES);
        float peak = 0.0f;
        for (std::size_t i = frames.size() - n; i < frames.size(); ++i) {
            const StereoFrame& f = frames[i];
            const float y = mode == PanMode::Position ? (f.l + f.r) * 0.5f : std::sqrt((f.l * f.l + f.r * f.r) * 0.5f);
            peak = std::max(peak, std::abs(y));
        }
        return peak;
    }

    void render_braille_pan(const std::vector<StereoFrame>& frames,
                            int cols,
                            int rows,
                            PanMode mode,
                            float gain,
                            BrailleBuffer& out) {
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
            const auto p = pan_point(frames[i], mode);
            if (!p) continue;
            braille_plot(out, cols, rows, to_dot(p->x, width), height - 1 - to_dot(p->y * gain, height)); // y は上向き
        }

        braille_finish(out, cols, rows);
    }

    std::string pan_axis(int cols, PanMode mode) {
        if (cols <= 0) return {};
        std::string line(static_cast<std::size_t>(cols), ' ');
        // 置けるところにだけ置く(前のラベルと 1 文字空ける)。中央の C を最優先にする。
        std::vector<bool> used(static_cast<std::size_t>(cols), false);
        auto place = [&](int col, const char* label) {
            const int len = static_cast<int>(std::char_traits<char>::length(label));
            if (len > cols) return;
            col = std::clamp(col, 0, cols - len);
            for (int c = std::max(0, col - 1); c < std::min(cols, col + len + 1); ++c) {
                if (used[static_cast<std::size_t>(c)]) return;
            }
            line.replace(static_cast<std::size_t>(col), static_cast<std::size_t>(len), label);
            for (int c = col; c < col + len; ++c) used[static_cast<std::size_t>(c)] = true;
        };

        place(cell_of(0.0f, cols), "C");
        if (mode == PanMode::Position) {
            place(0, "L");
            place(cols - 1, "R");
        } else {
            const float inner = phase_screen_x(1.0f);
            place(cell_of(-inner, cols), "L");
            place(cell_of(inner, cols), "R");
            place(0, "inv");
            place(cols - 3, "inv");
        }
        return line;
    }

    std::optional<float> stereo_correlation(const std::vector<StereoFrame>& frames) {
        const std::size_t n = std::min(frames.size(), PAN_CORRELATION_FRAMES);
        double lr = 0.0;
        double ll = 0.0;
        double rr = 0.0;
        for (std::size_t i = frames.size() - n; i < frames.size(); ++i) {
            const double l = frames[i].l;
            const double r = frames[i].r;
            lr += l * r;
            ll += l * l;
            rr += r * r;
        }
        // 両方とも無音なら決まらない。片側だけなら 0(積が 0 なので)。
        const double silence = static_cast<double>(PAN_SILENCE) * PAN_SILENCE * static_cast<double>(std::max<std::size_t>(n, 1));
        if (ll + rr < silence) return std::nullopt;
        const double denom = std::sqrt(ll * rr);
        if (denom <= 0.0) return 0.0f;
        return static_cast<float>(std::clamp(lr / denom, -1.0, 1.0));
    }

    std::string correlation_bar(std::optional<float> corr, int cols) {
        if (cols <= 0) return {};
        char label[16];
        if (corr) {
            std::snprintf(label, sizeof(label), "corr %+.2f ", static_cast<double>(*corr));
        } else {
            std::snprintf(label, sizeof(label), "corr  --   ");
        }
        std::string out = label;
        const int bar = cols - display_width(out);
        if (bar < 5) return shorten(out, cols);

        // 両端の ├ ┤ を除いた内側を -1〜+1 に割り当てる。
        const int inner = bar - 2;
        const int center = (inner - 1) / 2;
        int mark = center;
        if (corr) mark = static_cast<int>(std::lround((std::clamp(*corr, -1.0f, 1.0f) + 1.0f) * 0.5f * static_cast<float>(inner - 1)));
        const int lo = std::min(center, mark);
        const int hi = std::max(center, mark);

        out += "├";
        for (int i = 0; i < inner; ++i) {
            if (corr && i >= lo && i <= hi && lo != hi) out += "█";
            else if (i == center) out += "┼";
            else out += "─";
        }
        out += "┤";
        return out;
    }

} // namespace acr
