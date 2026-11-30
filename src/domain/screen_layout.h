#pragma once

// TUI の 1 画面をどの行に何を置くか。純粋な計算だけで、描くのは adapters/tui_ncurses。
//
// 上から:
//   ヘッダ 1 行 / エラー 1 行(あれば)/ メーター 2 行(L / R)/ レイテンシ 1 行(中継時)/
//   詳細(d で開閉)/ 主表示の見出し 1 行 / 主表示の本体(残り全部)/ キー一覧 1 行
//
// 主表示(いまは波形。今後ビジュアライザが増える)を広く取るのが目的。
// 端末が低くて足りないときは、詳細を削って主表示に MIN_VIEW_BODY_ROWS 行を残す。
namespace acr {

    constexpr int MIN_SCREEN_COLS = 40;
    constexpr int MIN_VIEW_BODY_ROWS = 3;

    struct LayoutRequest {
        int rows = 0;
        int cols = 0;
        bool error_line = false;   // エラーが 1 件以上あるか
        bool latency_line = false; // 中継しているか(--no-relay ではレイテンシ行を出さない)
        int details_lines = 0;     // 詳細を開いていればその行数、閉じていれば 0
    };

    struct ScreenLayout {
        bool fits = false;         // false なら端末が小さすぎる。以下の値は使わないこと
        int header_row = 0;
        int error_row = -1;        // -1 なら出さない
        int meter_row = 0;         // ここから 2 行
        int latency_row = -1;      // -1 なら出さない
        int details_row = 0;
        int details_rows = 0;      // 収まった分だけ。要求より少ないことがある
        int view_title_row = 0;
        int view_body_row = 0;
        int view_body_rows = 0;
        int footer_row = 0;
    };

    ScreenLayout layout_screen(const LayoutRequest& req);

} // namespace acr
