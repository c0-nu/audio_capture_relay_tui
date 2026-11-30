#include "domain/screen_layout.h"

#include <catch2/catch_test_macros.hpp>

using namespace acr;

namespace {

    LayoutRequest request(int rows, int cols, bool relay = true, int details = 0, bool error = false) {
        LayoutRequest r;
        r.rows = rows;
        r.cols = cols;
        r.latency_line = relay;
        r.details_lines = details;
        r.error_line = error;
        return r;
    }

} // namespace

TEST_CASE("24 行の端末で主表示に 18 行取れる", "[layout]") {
    const auto l = layout_screen(request(24, 80));
    REQUIRE(l.fits);
    CHECK(l.header_row == 0);
    CHECK(l.error_row == -1);
    CHECK(l.meter_row == 1);
    CHECK(l.latency_row == 3);
    CHECK(l.details_rows == 0);
    CHECK(l.view_title_row == 4);
    CHECK(l.view_body_row == 5);
    CHECK(l.view_body_rows == 18);
    CHECK(l.footer_row == 23);
}

TEST_CASE("行が重ならず、キー一覧が最下行に来る", "[layout]") {
    for (bool relay : {true, false}) {
        for (bool error : {true, false}) {
            for (int details : {0, 4}) {
                for (int rows : {7, 10, 24, 60}) {
                    const auto l = layout_screen(request(rows, 80, relay, details, error));
                    if (!l.fits) continue;
                    CHECK(l.footer_row == rows - 1);
                    CHECK(l.view_body_row + l.view_body_rows == l.footer_row);
                    CHECK(l.view_title_row + 1 == l.view_body_row);
                    CHECK(l.details_row + l.details_rows == l.view_title_row);
                    CHECK(l.view_body_rows >= 1);
                    CHECK((l.latency_row >= 0) == relay);
                    CHECK((l.error_row >= 0) == error);
                }
            }
        }
    }
}

TEST_CASE("詳細は主表示に最低行数を残せる分だけ出す", "[layout]") {
    // 広ければ全部出る
    auto l = layout_screen(request(40, 80, true, 4));
    REQUIRE(l.fits);
    CHECK(l.details_rows == 4);
    CHECK(l.view_body_rows == 40 - 4 - 4 - 2);

    // 低い端末では削られ、主表示に MIN_VIEW_BODY_ROWS が残る
    l = layout_screen(request(12, 80, true, 4));
    REQUIRE(l.fits);
    CHECK(l.details_rows == 12 - 4 - 2 - MIN_VIEW_BODY_ROWS);
    CHECK(l.view_body_rows == MIN_VIEW_BODY_ROWS);

    // さらに低ければ詳細は出さず、残りを全部主表示へ
    l = layout_screen(request(8, 80, true, 4));
    REQUIRE(l.fits);
    CHECK(l.details_rows == 0);
    CHECK(l.view_body_rows == 2);
}

TEST_CASE("中継しないときはレイテンシ行の分だけ主表示が広い", "[layout]") {
    const auto relay = layout_screen(request(24, 80, true));
    const auto visual = layout_screen(request(24, 80, false));
    REQUIRE(relay.fits);
    REQUIRE(visual.fits);
    CHECK(visual.view_body_rows == relay.view_body_rows + 1);
}

TEST_CASE("小さすぎる端末は fits = false", "[layout]") {
    CHECK_FALSE(layout_screen(request(24, MIN_SCREEN_COLS - 1)).fits);
    CHECK(layout_screen(request(24, MIN_SCREEN_COLS)).fits);
    CHECK_FALSE(layout_screen(request(6, 80, true)).fits);  // 本体に 1 行も残らない
    CHECK(layout_screen(request(7, 80, true)).fits);
    CHECK(layout_screen(request(6, 80, false)).fits);       // レイテンシ行が無い分 1 行少なくて済む
    CHECK_FALSE(layout_screen(request(0, 0)).fits);
}
