#pragma once

#include "domain/audio_format.h"
#include "domain/braille_canvas.h"
#include "domain/sample_history.h"

#include <cstddef>
#include <vector>

namespace acr {

    // 軸の取り方。s で切り替える。
    enum class LissajousMode {
        LeftRight, // x = L、y = R。モノラルは右上がりの斜め線
        MidSide,   // x = side (R-L)/2、y = mid (L+R)/2。モノラルは縦線、逆相は横線、左だけの音は左上がり(ゴニオメーターの向き)
    };

    // 1 回に打つ点の数(50ms = 表示 1 フレームぶん)。
    constexpr std::size_t LISSAJOUS_FRAMES = static_cast<std::size_t>(SAMPLE_RATE) / 20;
    static_assert(LISSAJOUS_FRAMES <= SAMPLE_HISTORY_FRAMES, "SampleHistory is too short for the Lissajous view");

    const char* lissajous_mode_label(LissajousMode mode);

    // 1 フレームを描く座標(-1〜+1 が画面の端)へ写す。gain は掛ける前。
    struct PlotPoint {
        float x = 0.0f;
        float y = 0.0f;
    };
    PlotPoint lissajous_point(const StereoFrame& f, LissajousMode mode);

    // 写した座標の |x|, |y| の最大。表示の auto 拡大に使う。
    float lissajous_peak(const std::vector<StereoFrame>& frames, LissajousMode mode);

    // frames(古い順)の末尾 LISSAJOUS_FRAMES 個を cols x rows セルに点で打つ。
    // 点字のドットはほぼ正方形なので、縦横同じドット数の正方形の領域を中央に取って描く
    // (縦横で目盛りが違うと、位相のずれが楕円の傾きとして正しく見えない)。
    // gain は表示だけの拡大率。はみ出した点は端に張り付く。
    void render_braille_lissajous(const std::vector<StereoFrame>& frames,
                                  int cols,
                                  int rows,
                                  LissajousMode mode,
                                  float gain,
                                  BrailleBuffer& out);

} // namespace acr
