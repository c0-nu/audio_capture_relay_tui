#include "domain/screen_layout.h"

#include <catch2/catch_test_macros.hpp>

using namespace acr;

namespace {

    LayoutRequest request(int rows, int cols, bool error = false) {
        LayoutRequest r;
        r.rows = rows;
        r.cols = cols;
        r.error_line = error;
        return r;
    }

} // namespace

TEST_CASE("ヘッダとキー一覧の間を全部枠の領域にする", "[layout]") {
    const auto l = layout_screen(request(24, 80));
    REQUIRE(l.fits);
    CHECK(l.header_row == 0);
    CHECK(l.error_row == -1);
    CHECK(l.panes.y == 1);
    CHECK(l.panes.h == 22);
    CHECK(l.panes.x == 0);
    CHECK(l.panes.w == 80);
    CHECK(l.footer_row == 23);
}

TEST_CASE("エラーがあればヘッダの下に 1 行取り、その分だけ枠の領域が減る", "[layout]") {
    const auto l = layout_screen(request(24, 80, true));
    REQUIRE(l.fits);
    CHECK(l.error_row == 1);
    CHECK(l.panes.y == 2);
    CHECK(l.panes.h == 21);
    CHECK(l.panes.y + l.panes.h == l.footer_row);
}

TEST_CASE("小さすぎる端末は fits = false", "[layout]") {
    CHECK_FALSE(layout_screen(request(24, MIN_SCREEN_COLS - 1)).fits);
    CHECK(layout_screen(request(24, MIN_SCREEN_COLS)).fits);
    CHECK(layout_screen(request(4, 80)).fits);        // ヘッダ + 枠 2 行 + キー一覧
    CHECK_FALSE(layout_screen(request(3, 80)).fits);
    CHECK_FALSE(layout_screen(request(4, 80, true)).fits);
    CHECK_FALSE(layout_screen(request(0, 0)).fits);
}
