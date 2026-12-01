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
    // 縦 = モノラル (L+R)/2 の値(オシロと同じ量)に取って点で打つ。
    //
    // ゴニオメーター(リサージュの mid/side)は横が L-R の「振幅」なので、定位が角度として
    // 見える。こちらは横を音量で割った「位置」にしてあるので、音量に関係なく定位が横位置で
    // 読める。代わりに逆相の成分は見えない(L = -R は中央の 0 に潰れる)。位相はリサージュで見る。

    // 1 回に打つ点の数(50ms = 表示 1 フレームぶん)。リサージュと揃える。
    constexpr std::size_t PAN_SCOPE_FRAMES = LISSAJOUS_FRAMES;

    // これより小さい(両チャンネルとも約 -80dBFS 未満)サンプルは定位が決まらないので打たない。
    // 無音で L = R = 0 を「左端」と読まないため。
    constexpr float PAN_SILENCE = 1e-4f;

    // 描くときは、その回の最大(|L|, |R| の大きい方)の 1 割(-20dB)未満の点も打たない。
    // ゼロクロス付近では複数の音が打ち消し合って |L| と |R| の比がでたらめになり、
    // 実際の音楽を流すと中央の高さに左右いっぱいの横線が出る(実測)。音としてはほぼ寄与しない点。
    constexpr float PAN_RELATIVE_FLOOR = 0.1f;

    // 定位。-1 が左端、0 が中央、+1 が右端。
    // 等パワーのパンポット(L = cos θ, R = sin θ)の位置がそのまま線形に出るよう、
    // |L| と |R| の比を角度にして取る。PAN_SILENCE 未満なら nullopt。
    std::optional<float> pan_position(const StereoFrame& f);

    // 打つ点の座標(x = 定位、y = モノラル)。定位が決まらなければ nullopt。
    std::optional<PlotPoint> pan_point(const StereoFrame& f);

    // 打つ点の |y| の最大。表示の auto 拡大に使う(拡大が効くのは縦だけ)。
    float pan_peak(const std::vector<StereoFrame>& frames);

    // frames(古い順)の末尾 PAN_SCOPE_FRAMES 個を cols x rows セルいっぱいに点で打つ。
    // 縦と横は別の量なので、リサージュと違って正方形にはしない。
    // 小さすぎる点は打たない(PAN_SILENCE と PAN_RELATIVE_FLOOR)。
    // gain は縦だけに掛ける表示の拡大率。はみ出した点は上下の端に張り付く。
    void render_braille_pan(const std::vector<StereoFrame>& frames, int cols, int rows, float gain, BrailleBuffer& out);

    // 本体の下に置く目盛り(左端に L、中央に C、右端に R)。幅は cols セル。
    std::string pan_axis(int cols);

} // namespace acr
