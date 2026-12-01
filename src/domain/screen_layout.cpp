#include "domain/screen_layout.h"

namespace acr {

    ScreenLayout layout_screen(const LayoutRequest& req) {
        ScreenLayout l;
        if (req.cols < MIN_SCREEN_COLS) return l;

        int row = 0;
        l.header_row = row++;
        if (req.error_line) l.error_row = row++;

        l.footer_row = req.rows - 1;
        const int area_rows = l.footer_row - row;
        if (area_rows < MIN_PANE_AREA_ROWS) return l;

        l.panes = {0, row, req.cols, area_rows};
        l.fits = true;
        return l;
    }

} // namespace acr
