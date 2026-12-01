#pragma once

// TUI の 1 画面の大枠。純粋な計算だけで、描くのは adapters/tui_ncurses。
//
// 上から: ヘッダ 1 行 / エラー 1 行(あれば)/ 枠の領域(残り全部)/ キー一覧 1 行
//
// 枠の領域の中(メーター・ビジュアライザ・詳細をどう並べるか)は tiling と pane_set が決める。
#include "tiling/layout.h"

namespace acr {

    constexpr int MIN_SCREEN_COLS = 40;
    constexpr int MIN_PANE_AREA_ROWS = 2; // 枠 1 つ(見出し + 1 行)が入る高さ

    struct LayoutRequest {
        int rows = 0;
        int cols = 0;
        bool error_line = false; // エラーが 1 件以上あるか
    };

    struct ScreenLayout {
        bool fits = false;   // false なら端末が小さすぎる。以下の値は使わないこと
        int header_row = 0;
        int error_row = -1;  // -1 なら出さない
        tiling::Rect panes;  // 枠を並べる領域
        int footer_row = 0;
    };

    ScreenLayout layout_screen(const LayoutRequest& req);

} // namespace acr
