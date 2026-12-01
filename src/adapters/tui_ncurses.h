#pragma once

#include "domain/pane_set.h"
#include "domain/relay_config.h"
#include "domain/shared_state.h"

namespace acr {

    // TUI の表示まわりの初期値。触るのは表示スレッドだけなので SharedState には置かない。
    struct TuiSettings {
        PaneSet panes;         // 起動時の枠の組み(既定か、保存してあったもの)
        PaneDefaults defaults; // レイアウトモードの「既定に戻す」と、新しい枠の描き方
        bool mouse = true;     // クリックで枠を選ぶ・境界をドラッグする
    };

    // ncurses の全画面 TUI。キー入力もここで拾う。
    // st.running が false になるまで戻らない(呼び出しスレッドを占有する)。
    // 戻り値は終了時の枠の組み(保存するのは呼び出し側)。
    PaneSet run_tui(SharedState& st, const RelayConfig& cfg, const TuiSettings& initial);

} // namespace acr
