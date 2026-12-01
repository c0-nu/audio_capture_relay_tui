#pragma once

#include "domain/audio_format.h"
#include "domain/braille_canvas.h"
#include "domain/lissajous.h"
#include "domain/sample_history.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace acr {

    // 定位スコープ。サンプルごとに横 = 定位(左に寄った音は左、右なら右、モノラルは中央)、
    // 縦 = 振幅に取って点で打つ。
    //
    // ゴニオメーター(リサージュの mid/side)は横が L-R の「振幅」なので、定位が角度として
    // 見える。こちらは横を音量で割った「位置」にしてあるので、音量に関係なく定位が横位置で
    // 読める。

    // 横軸の取り方。s で切り替える。
    enum class PanMode {
        // 横 = |L| と |R| の比から出した定位(L〜R)、縦 = モノラル (L+R)/2(オシロと同じ量)。
        // 符号を見ないので逆相は見えない(L = -R は中央の 0 に潰れる)。
        Position,
        // 横 = 符号込みの角度。L〜R の外側に逆相の領域を続け、両端が完全な逆相(L = -R)。
        // 左端と右端は同じ状態(角度は 1 周でつながっている)。一部だけ逆相の音は L / R の少し外に出る。
        // 縦 = 符号付きの振幅 ±√(L²+R²)/√2。モノラルなら (L+R)/2 と同じ値になり、逆相でも潰れない。
        Phase,
    };

    const char* pan_mode_label(PanMode mode);

    // 1 回に打つ点の数(50ms = 表示 1 フレームぶん)。リサージュと揃える。
    constexpr std::size_t PAN_SCOPE_FRAMES = LISSAJOUS_FRAMES;

    // これより小さい(両チャンネルとも約 -80dBFS 未満)サンプルは定位が決まらないので打たない。
    // 無音で L = R = 0 を「左端」と読まないため。
    constexpr float PAN_SILENCE = 1e-4f;

    // 描くときは、その回の最大(|L|, |R| の大きい方)の 1 割(-20dB)未満の点も打たない。
    // ゼロクロス付近では複数の音が打ち消し合って |L| と |R| の比がでたらめになり、
    // 実際の音楽を流すと中央の高さに左右いっぱいの横線が出る(実測)。音としてはほぼ寄与しない点。
    constexpr float PAN_RELATIVE_FLOOR = 0.1f;

    // Phase で、片側の逆相の領域が横幅に占める割合。L〜R の幅は 1 - 2 × これ。
    // 1/4 にすると角度に対して線形だが、L〜R が半分の幅になる。逆相の領域は細かく読めなくてよいので
    // 圧縮している。
    constexpr float PAN_PHASE_ZONE = 0.125f;

    // 定位。-1 が左端、0 が中央、+1 が右端。
    // 等パワーのパンポット(L = cos θ, R = sin θ)の位置がそのまま線形に出るよう、
    // |L| と |R| の比を角度にして取る。PAN_SILENCE 未満なら nullopt。
    std::optional<float> pan_position(const StereoFrame& f);

    // 符号込みの定位。-1 が L だけ、0 が中央、+1 が R だけ、±2 が完全な逆相(どちらも同じ状態)。
    // 同相の音では pan_position と同じ値。PAN_SILENCE 未満なら nullopt。
    std::optional<float> phase_position(const StereoFrame& f);

    // phase_position(-2〜+2)を画面の横位置(-1〜+1)へ。L〜R の外側を PAN_PHASE_ZONE に圧縮する。
    float phase_screen_x(float u);

    // 打つ点の座標(どちらも -1〜+1。x は画面の横位置)。定位が決まらなければ nullopt。
    std::optional<PlotPoint> pan_point(const StereoFrame& f, PanMode mode);

    // 打つ点の |y| の最大。表示の auto 拡大に使う(拡大が効くのは縦だけ)。
    float pan_peak(const std::vector<StereoFrame>& frames, PanMode mode);

    // frames(古い順)の末尾 PAN_SCOPE_FRAMES 個を cols x rows セルいっぱいに点で打つ。
    // 縦と横は別の量なので、リサージュと違って正方形にはしない。
    // 小さすぎる点は打たない(PAN_SILENCE と PAN_RELATIVE_FLOOR)。
    // gain は縦だけに掛ける表示の拡大率。はみ出した点は上下の端に張り付く。
    void render_braille_pan(const std::vector<StereoFrame>& frames,
                            int cols,
                            int rows,
                            PanMode mode,
                            float gain,
                            BrailleBuffer& out);

    // 本体の下に置く目盛り。Position は L / C / R、Phase はさらに両端に inv(逆相)。幅は cols セル。
    std::string pan_axis(int cols, PanMode mode);

    // 位相相関(-1〜+1)。Σ LR / √(ΣL² ΣR²) を直近 PAN_CORRELATION_FRAMES で取る。
    // +1 は同相(モノラル)、0 は無相関(広いステレオ、または片側だけ)、-1 は逆相。
    // 両方とも無音なら nullopt。
    constexpr std::size_t PAN_CORRELATION_FRAMES = static_cast<std::size_t>(SAMPLE_RATE) / 10; // 100ms
    static_assert(PAN_CORRELATION_FRAMES <= SAMPLE_HISTORY_FRAMES, "SampleHistory is too short for the correlation");
    std::optional<float> stereo_correlation(const std::vector<StereoFrame>& frames);

    // 相関の 1 行(例: "corr +0.82 ├──────┼████──┤")。中央から値の位置までを塗る。幅は cols セル。
    std::string correlation_bar(std::optional<float> corr, int cols);

} // namespace acr
