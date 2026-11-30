#pragma once

#include "domain/wave_history.h"

#include <string>
#include <vector>

namespace acr {

    // 主表示(波形・オシロ)の縦の拡大率。音そのもの・メーター・中継には効かない。
    // 段階は ×1, ×2, ×4, ×8, ×16(6dB 刻み)と、その上の auto。{ / } で上下する。
    constexpr float DISPLAY_GAIN_STEPS[] = {1.0f, 2.0f, 4.0f, 8.0f, 16.0f};
    constexpr int DISPLAY_GAIN_FIXED_COUNT = static_cast<int>(sizeof(DISPLAY_GAIN_STEPS) / sizeof(DISPLAY_GAIN_STEPS[0]));
    constexpr int DISPLAY_GAIN_AUTO = DISPLAY_GAIN_FIXED_COUNT; // 最上段
    constexpr int DISPLAY_GAIN_DEFAULT = 0;                    // ×1

    // auto で狙う高さ(ピークが画面の上下端に対してこの割合になるように)。
    constexpr float AUTO_GAIN_TARGET = 0.8f;
    // auto の上限。-60dBFS の音が画面の 6% 程度になる。
    constexpr float AUTO_GAIN_MAX = 64.0f;
    // auto が倍率を上げる速さの上限(1 秒あたりの倍率)。下げるのは即座。
    constexpr float AUTO_GAIN_RISE_PER_SEC = 2.0f;

    int display_gain_up(int level);
    int display_gain_down(int level);
    bool display_gain_is_auto(int level);

    // 固定段の倍率。auto のときは 1(呼び出し側は auto_gain_step の値を使う)。
    float display_gain_fixed(int level);

    // バケット列の絶対値の最大。
    float wave_peak(const std::vector<WaveBucket>& buckets);

    // auto の倍率を 1 表示フレーム分進める。
    // ピークが大きくなったら即座に下げ、小さくなったら AUTO_GAIN_RISE_PER_SEC までの速さで上げる
    // (毎フレーム目標へ飛ばすと、音の強弱で絵の大きさが震える)。
    // current <= 0 は「まだ決まっていない」で、目標へそのまま飛ぶ(auto に入った瞬間)。
    // ピークが -60dBFS 未満(無音とみなす)なら倍率を据え置く(雑音を拡大しない)。
    float auto_gain_step(float current, float peak, float dt_seconds);

    // 見出しに出す表記。"x4" / "auto x12"。
    std::string display_gain_label(int level, float applied_gain);

} // namespace acr
