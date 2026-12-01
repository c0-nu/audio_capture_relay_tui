#pragma once

// TUI の枠の組み(タイル型レイアウト + 枠ごとの中身と設定)。純粋なデータと、それへの操作。
//
// 木の形と大きさは tiling::Layout が持ち、ここは PaneId -> 中身 の対応を持つ。
// 枠ごとの描き方(s)・拡大({ })・時間幅([ ])は枠ごとに別。同じ種類を 2 つの枠に
// 出したとき、片方だけ拡大する、といったことができる。
#include "domain/lissajous.h"
#include "domain/oscilloscope.h"
#include "domain/pan_scope.h"
#include "domain/pane_kind.h"
#include "domain/display_gain.h"
#include "domain/spectrum.h"
#include "domain/view_kind.h"
#include "domain/waveform.h"
#include "tiling/editor.h"
#include "tiling/layout.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace acr {

    struct PaneSettings {
        PaneKind kind = PaneKind::Waveform;
        WaveformStyle style = WaveformStyle::Envelope;     // 波形とオシロの描き方
        LissajousMode lissajous = LissajousMode::LeftRight; // リサージュの軸
        SpectrumStyle spectrum = SpectrumStyle::Bars;      // スペクトラムの描き方
        PanMode pan = PanMode::Position;                   // 定位スコープの横軸
        int scope_timebase = SCOPE_DEFAULT_TIMEBASE;       // SCOPE_TIMEBASES_MS の添字
        int gain_level = DISPLAY_GAIN_DEFAULT;             // 縦の拡大
    };

    struct PaneSet {
        tiling::Layout layout;
        std::map<tiling::PaneId, PaneSettings> settings;
    };

    // 枠の 1 行目は見出し(枠の名前と状態。選択中の枠はここが反転する)。
    constexpr int PANE_TITLE_ROWS = 1;

    // メーターの枠: 見出し + L + R (+ 中継時はレイテンシ行)
    int meters_pane_rows(bool relay);
    // 詳細の行数(Source / Stream、中継時は Sink / Fixes も)と、見出し込みの枠の高さ
    int details_line_count(bool relay);
    int details_pane_rows(bool relay);

    tiling::PlaceOptions pane_place_options();

    struct PaneDefaults {
        bool relay = true;
        ViewKind view = ViewKind::Waveform;
        WaveformStyle style = WaveformStyle::Envelope;
        bool details = false;
    };

    // 既定のレイアウト。上にメーター(行数固定)、下にビジュアライザ、詳細を開くなら最下段。
    // 枠に分ける前の画面と同じ並び。
    PaneSet default_panes(const PaneDefaults& d);

    // その種類の最初の枠(panes() の順)。
    std::optional<tiling::PaneId> find_pane(const PaneSet& set, PaneKind kind);

    // d の挙動。詳細の枠があれば閉じ、無ければ画面の最下段に足す。
    PaneSet toggle_details(const PaneSet& set, bool relay);

    // レイアウトモードの結果を取り込む。作られた枠には style の波形を入れ、閉じた枠の設定は捨てる。
    PaneSet apply_edit(const PaneSet& set, const tiling::EditResult& result, WaveformStyle style);

    // 保存形式。枠のラベルは中身の名前(例: (col 4 meters waveform))。設定は保存しない。
    std::string panes_to_text(const PaneSet& set);
    // 知らないラベルが 1 つでもあれば全体を読まない(中途半端に復元しない)。
    std::optional<PaneSet> panes_from_text(std::string_view text, WaveformStyle style);

    // 別のモード(中継の有無)で保存したレイアウトを読んだとき、メーターと詳細の枠の高さを
    // このモードの行数に合わせる。直すのは「もう片方のモードの標準の行数で固定」されている枠だけで、
    // 利用者が動かした高さはそのまま。合わせないと 1〜2 行の空行が残るか、行が隠れる。
    PaneSet adapt_fixed_rows(const PaneSet& set, bool relay);

    // 起動時の枠の組み。保存済みがあって使ってよいならそれ、無ければ既定。
    // 保存済みが読めなかったら既定にして saved_unreadable を立てる(エラー行に出すのは呼び出し側)。
    // --details は保存済みのレイアウトにも効かせる(詳細の枠が無ければ足す)。
    struct InitialPanes {
        PaneSet panes;
        bool saved_unreadable = false;
    };

    InitialPanes initial_panes(const std::optional<std::string>& saved, const PaneDefaults& d, bool use_saved);

} // namespace acr
