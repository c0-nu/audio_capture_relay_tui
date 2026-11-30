#pragma once

#include "domain/relay_config.h"
#include "domain/shared_state.h"
#include "domain/view_kind.h"
#include "domain/waveform.h"

namespace acr {

    // TUI の表示まわりの初期値。触るのは表示スレッドだけなので SharedState には置かない。
    struct TuiSettings {
        ViewKind view = ViewKind::Waveform;                     // 主表示の種類。--view / --no-waveform
        WaveformStyle waveform_style = WaveformStyle::Envelope; // --waveform-style
        bool details = false;                                   // 詳細を開いた状態で始めるか。--details
    };

    // ncurses の全画面 TUI。キー入力もここで拾う。
    // st.running が false になるまで戻らない(呼び出しスレッドを占有する)。
    void run_tui(SharedState& st, const RelayConfig& cfg, const TuiSettings& initial);

} // namespace acr
