#pragma once

#include <optional>
#include <string>

namespace acr {

    // TUI の主表示に何を描くか。v で上から順に巡回する。
    enum class ViewKind {
        Waveform, // 数秒分の波形(WaveHistory)
        Scope,    // 直近の生信号をトリガで揃えて描く(SampleHistory)
        Lissajous,// L / R を x / y に取って点で打つ(SampleHistory)
        Spectrum, // FFT の振幅を対数周波数・dB で描く(SampleHistory)
        Hidden,   // 何も描かない
    };

    ViewKind next_view(ViewKind v);

    // 表示・CLI 用の名前("waveform" / "scope" / "lissajous" / "spectrum" / "none")。
    const char* view_kind_name(ViewKind v);

    std::optional<ViewKind> parse_view_kind(const std::string& s);

} // namespace acr
