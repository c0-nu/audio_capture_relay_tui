#include "domain/spectrum.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace acr {

    const char* spectrum_style_name(SpectrumStyle style) {
        return style == SpectrumStyle::Line ? "line" : "bars";
    }

    void fft_inplace(std::vector<std::complex<float>>& a) {
        const std::size_t n = a.size();
        if (n < 2) return;

        // ビット反転の並べ替え
        for (std::size_t i = 1, j = 0; i < n; ++i) {
            std::size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }

        for (std::size_t len = 2; len <= n; len <<= 1) {
            const double angle = -2.0 * std::numbers::pi / static_cast<double>(len);
            const std::complex<float> step(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)));
            for (std::size_t i = 0; i < n; i += len) {
                std::complex<float> w(1.0f, 0.0f);
                for (std::size_t k = 0; k < len / 2; ++k) {
                    const std::complex<float> u = a[i + k];
                    const std::complex<float> v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                    w *= step;
                }
            }
        }
    }

    SpectrumAnalyzer::SpectrumAnalyzer()
    : window_(SPECTRUM_FFT_SIZE), work_(SPECTRUM_FFT_SIZE) {
        const double n = static_cast<double>(SPECTRUM_FFT_SIZE);
        for (std::size_t i = 0; i < SPECTRUM_FFT_SIZE; ++i) {
            window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / n));
        }
    }

    void SpectrumAnalyzer::analyze(const std::vector<StereoFrame>& frames, std::vector<float>& amplitudes) {
        const std::size_t n = SPECTRUM_FFT_SIZE;
        const std::size_t have = std::min(frames.size(), n);
        const std::size_t pad = n - have;
        const std::size_t first = frames.size() - have;

        for (std::size_t i = 0; i < pad; ++i) work_[i] = 0.0f;
        for (std::size_t i = 0; i < have; ++i) {
            const StereoFrame& f = frames[first + i];
            work_[pad + i] = std::complex<float>((f.l + f.r) * 0.5f * window_[pad + i], 0.0f);
        }

        fft_inplace(work_);

        // Hann 窓の係数和は N/2。片側スペクトルなので 2 倍して、フルスケールの正弦波が 1 になる。
        const float scale = 4.0f / static_cast<float>(n);
        amplitudes.resize(n / 2 + 1);
        for (std::size_t k = 0; k <= n / 2; ++k) amplitudes[k] = std::abs(work_[k]) * scale;
    }

    float spectrum_x_of_hz(float hz, int columns) {
        if (columns <= 1) return 0.0f;
        const float lo = std::log(SPECTRUM_MIN_HZ);
        const float hi = std::log(SPECTRUM_MAX_HZ);
        return (std::log(std::max(hz, 1.0f)) - lo) / (hi - lo) * static_cast<float>(columns - 1);
    }

    void spectrum_columns(const std::vector<float>& amplitudes, int columns, std::vector<float>& out) {
        out.assign(static_cast<std::size_t>(std::max(columns, 0)), 0.0f);
        if (columns <= 0 || amplitudes.size() < 2) return;

        const float bin_hz = static_cast<float>(SAMPLE_RATE) / static_cast<float>((amplitudes.size() - 1) * 2);
        const float last_bin = static_cast<float>(amplitudes.size() - 1);
        const float lo = std::log(SPECTRUM_MIN_HZ);
        const float span = std::log(SPECTRUM_MAX_HZ) - lo;

        auto hz_at_edge = [&](float x) { return std::exp(lo + span * x / static_cast<float>(columns)); };
        auto interp = [&](float bin) {
            bin = std::clamp(bin, 0.0f, last_bin);
            const auto i = static_cast<std::size_t>(bin);
            const std::size_t j = std::min(i + 1, amplitudes.size() - 1);
            const float t = bin - static_cast<float>(i);
            return amplitudes[i] * (1.0f - t) + amplitudes[j] * t;
        };

        for (int c = 0; c < columns; ++c) {
            const float b_lo = hz_at_edge(static_cast<float>(c)) / bin_hz;
            const float b_hi = hz_at_edge(static_cast<float>(c + 1)) / bin_hz;
            const auto first = static_cast<std::size_t>(std::ceil(b_lo));
            const auto last = static_cast<std::size_t>(std::min(std::floor(b_hi), last_bin));
            float v = 0.0f;
            if (first <= last) {
                for (std::size_t k = first; k <= last; ++k) v = std::max(v, amplitudes[k]);
            } else {
                v = interp((b_lo + b_hi) * 0.5f); // 列がビンの間に落ちた(低域)
            }
            out[static_cast<std::size_t>(c)] = v;
        }
    }

    void hold_spectrum(std::vector<float>& held_db, const std::vector<float>& column_amplitudes, float dt_seconds) {
        const bool reset = held_db.size() != column_amplitudes.size();
        if (reset) held_db.assign(column_amplitudes.size(), SPECTRUM_FLOOR_DB);
        const float fall = SPECTRUM_FALL_DB_PER_SEC * std::max(0.0f, dt_seconds);

        for (std::size_t i = 0; i < column_amplitudes.size(); ++i) {
            const float a = column_amplitudes[i];
            const float db = a > 0.0f ? std::max(20.0f * std::log10(a), SPECTRUM_FLOOR_DB) : SPECTRUM_FLOOR_DB;
            held_db[i] = reset ? db : std::max(db, held_db[i] - fall);
        }
    }

    void render_braille_spectrum(const std::vector<float>& held_db,
                                 int cols,
                                 int rows,
                                 SpectrumStyle style,
                                 float gain,
                                 BrailleBuffer& out) {
        braille_begin(out, cols, rows);
        if (cols <= 0 || rows <= 0) return;

        const int pixel_w = cols * 2;
        const int pixel_h = rows * 4;
        const float gain_db = 20.0f * std::log10(std::max(gain, 1e-6f));

        // dB -> 上からのドット位置。下端(pixel_h)は「何も無い」。
        auto top_of = [&](float db) {
            const float t = std::clamp((db + gain_db - SPECTRUM_FLOOR_DB) / -SPECTRUM_FLOOR_DB, 0.0f, 1.0f);
            return pixel_h - static_cast<int>(std::lround(t * static_cast<float>(pixel_h)));
        };

        int prev_top = -1;
        for (int x = 0; x < pixel_w && x < static_cast<int>(held_db.size()); ++x) {
            const int top = top_of(held_db[static_cast<std::size_t>(x)]);
            if (style == SpectrumStyle::Bars) {
                for (int y = top; y < pixel_h; ++y) braille_plot(out, cols, rows, x, y);
            } else {
                // 外形線。隣の列と離れていたら縦に繋ぐ。下端に落ちた列は底に線を引く。
                const int y = std::min(top, pixel_h - 1);
                int from = y;
                int to = y;
                if (prev_top >= 0) {
                    from = std::min(y, prev_top);
                    to = std::max(y, prev_top);
                }
                for (int yy = from; yy <= to; ++yy) braille_plot(out, cols, rows, x, yy);
                prev_top = y;
            }
        }

        braille_finish(out, cols, rows);
    }

    std::string spectrum_axis(int cols) {
        if (cols <= 0) return {};
        std::string line(static_cast<std::size_t>(cols), ' ');
        struct Tick { float hz; const char* label; };
        static constexpr Tick TICKS[] = {
            {50, "50"}, {100, "100"}, {200, "200"}, {500, "500"}, {1000, "1k"},
            {2000, "2k"}, {5000, "5k"}, {10000, "10k"}, {20000, "20k"},
        };

        int free_from = 0; // ここより左には置かない(前のラベルと 1 文字空ける)
        for (const Tick& t : TICKS) {
            // ドット列の位置をセル列へ
            const int col = static_cast<int>(spectrum_x_of_hz(t.hz, cols * 2)) / 2;
            const int len = static_cast<int>(std::char_traits<char>::length(t.label));
            if (col < free_from || col + len > cols) continue;
            line.replace(static_cast<std::size_t>(col), static_cast<std::size_t>(len), t.label);
            free_from = col + len + 1;
        }
        return line;
    }

} // namespace acr
