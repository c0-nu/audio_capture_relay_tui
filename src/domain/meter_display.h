#pragma once

#include <string>

// レベルメーターの表示側(dB 換算・バー・数値の文字列化)。
// 測る側は level_meter.h。ここは「測った値をどう見せるか」だけを持つ。
//
// 目盛りは dBFS。線形(0〜1)のままだと、普通の音量の rms は 1 割程度しか振れず、
// 小さい音はほぼ見えない。人の耳の感じ方にも dB のほうが近い。
namespace acr {

    // バーの左端に対応する dBFS。これより小さい音はバーに出ない。
    constexpr float METER_FLOOR_DB = -60.0f;

    // 線形の振幅(1.0 = フルスケール)を dBFS に。0 以下は -infinity。
    float amplitude_to_db(float amplitude);

    // 振幅をバー上の位置(0.0〜1.0)に。METER_FLOOR_DB が 0、0dBFS が 1。
    float meter_fraction(float amplitude);

    // rms を塗り(█)、rms〜peak を薄い塗り(▒)、残りを点(·)で描いたバー。
    // 戻り値はちょうど width セル分(UTF-8 なのでバイト数とは一致しない)。
    std::string level_bar(float rms, float peak, int width);

    // "-12.3dB" / "-6.0dB" / "-inf" の形。空白を含まない(--no-tui の key=value にそのまま使える)。
    // 桁を揃えるのは表示側の仕事(最長 7 文字)。
    std::string format_db(float amplitude);

    // ピークがどれだけ上限に近いか。表示の色分けに使う。
    enum class LevelZone {
        Normal,
        Hot,   // -6dBFS 以上
        Clip,  // -1dBFS 以上(割れる直前か、すでに割れている)
    };
    LevelZone level_zone(float peak);

} // namespace acr
