#include "domain/screen_layout.h"

#include <algorithm>

namespace acr {

    ScreenLayout layout_screen(const LayoutRequest& req) {
        ScreenLayout l;
        if (req.cols < MIN_SCREEN_COLS) return l;

        int row = 0;
        l.header_row = row++;
        if (req.error_line) l.error_row = row++;
        l.meter_row = row;
        row += 2;
        if (req.latency_line) l.latency_row = row++;

        // ここから下は 詳細 + 見出し 1 + 本体 + キー一覧 1 で分け合う。
        const int remaining = req.rows - row - 2;
        if (remaining < 1) return l; // 本体に 1 行も残らない

        // 詳細は主表示に MIN_VIEW_BODY_ROWS を残せる分だけ。主表示がそれ未満しか
        // 取れない端末では詳細を出さず、残りを全部主表示へ回す。
        l.details_row = row;
        l.details_rows = std::clamp(remaining - MIN_VIEW_BODY_ROWS, 0, std::max(0, req.details_lines));
        row += l.details_rows;

        l.view_title_row = row++;
        l.view_body_row = row;
        l.footer_row = req.rows - 1;
        l.view_body_rows = l.footer_row - l.view_body_row;
        l.fits = true;
        return l;
    }

} // namespace acr
