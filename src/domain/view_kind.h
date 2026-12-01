#pragma once

#include <optional>
#include <string>

namespace acr {

    // --view で選ぶ、起動時のビジュアライザ(既定のレイアウトに置く枠)。
    // 実行中の枠の中身は PaneKind(pane_kind.h)で持つ。
    enum class ViewKind {
        Waveform, // 数秒分の波形(WaveHistory)
        Scope,    // 直近の生信号をトリガで揃えて描く(SampleHistory)
        Lissajous,// L / R を x / y に取って点で打つ(SampleHistory)
        Pan,      // 横 = 定位、縦 = モノラルで点を打つ(SampleHistory)
        Spectrum, // FFT の振幅を対数周波数・dB で描く(SampleHistory)
        Hidden,   // ビジュアライザの枠を置かない(--view none / --no-waveform)
    };

    // 表示・CLI 用の名前("waveform" / "scope" / "lissajous" / "pan" / "spectrum" / "none")。
    const char* view_kind_name(ViewKind v);

    std::optional<ViewKind> parse_view_kind(const std::string& s);

} // namespace acr
