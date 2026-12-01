#pragma once

#include "domain/view_kind.h"

#include <optional>
#include <string>

namespace acr {

    // 枠 1 つに何を描くか。
    enum class PaneKind {
        Meters,    // L / R のレベルメーター(中継時はレイテンシ行も)
        Details,   // デバイスの内部名やドリフト補正のカウンタ
        Waveform,  // 以下はビジュアライザ。v で巡回する
        Scope,
        Lissajous,
        Pan,       // 横 = 定位、縦 = モノラル(pan_scope.h)
        Spectrum,
    };

    bool is_visualizer(PaneKind k);

    // v の巡回(波形 -> オシロ -> リサージュ -> 定位 -> スペクトラム -> 波形)。ビジュアライザ以外はそのまま。
    PaneKind next_visualizer(PaneKind k);

    // レイアウトモードでの中身の切り替え。全種類を巡回する。
    PaneKind next_pane_kind(PaneKind k);

    // 保存形式・見出し用の名前("meters" / "details" / "waveform" / …)。
    const char* pane_kind_name(PaneKind k);
    std::optional<PaneKind> parse_pane_kind(const std::string& s);

    // --view の値から。none(Hidden)ならビジュアライザの枠を作らない。
    std::optional<PaneKind> pane_kind_of(ViewKind v);

} // namespace acr
