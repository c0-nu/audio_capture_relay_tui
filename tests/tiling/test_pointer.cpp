#include "tiling/pointer.h"

#include <catch2/catch_test_macros.hpp>

using namespace tiling;

namespace {

    constexpr Rect AREA{0, 0, 81, 24};

    // 1 | 2 / 3。1 は x 0〜39、境界線は x 40、2 と 3 は x 41〜80。2 は y 0〜11、3 は y 12〜23。
    Layout three_panes() {
        auto a = split(make_layout(), 1, Direction::Right);
        REQUIRE(a);
        auto b = split(a->layout, a->created, Direction::Down);
        REQUIRE(b);
        return b->layout;
    }

    Rect rect_of(const Layout& l, PaneId pane) {
        for (const Placed& p : place(l, AREA).panes)
            if (p.pane == pane) return p.rect;
        FAIL("pane not placed");
        return {};
    }

    struct Session {
        Layout layout = three_panes();
        PointerState state;
        PointerResult last{};

        Session& act(PointerAction a, int x, int y) {
            last = pointer(layout, state, a, x, y, AREA);
            layout = last.layout;
            state = last.state;
            return *this;
        }
        Session& press(int x, int y) { return act(PointerAction::Press, x, y); }
        Session& motion(int x, int y) { return act(PointerAction::Motion, x, y); }
        Session& release(int x, int y) { return act(PointerAction::Release, x, y); }
    };

} // namespace

TEST_CASE("境界の取っ手は縦線の列と、下側の枠の 1 行目", "[tiling][pointer]") {
    const Layout l = three_panes();
    const Placement p = place(l, AREA);
    REQUIRE(rect_of(l, 1).w == 40);
    REQUIRE(rect_of(l, 3).y == 12);

    auto a = edge_at(p, AREA, 40, 5);
    REQUIRE(a);
    CHECK(a->pane == 2);
    CHECK(a->edge == Direction::Left);

    auto b = edge_at(p, AREA, 40, 20);
    REQUIRE(b);
    CHECK(b->pane == 3);

    auto c = edge_at(p, AREA, 60, 12);
    REQUIRE(c);
    CHECK(c->pane == 3);
    CHECK(c->edge == Direction::Up);

    CHECK_FALSE(edge_at(p, AREA, 10, 12)); // 1 の中(上下の境界は右側だけ)
    CHECK_FALSE(edge_at(p, AREA, 60, 0));  // 画面の上端は境界ではない
    CHECK_FALSE(edge_at(p, AREA, 0, 5));   // 画面の左端も
}

TEST_CASE("gap がある向きは、gap の行だけが取っ手になる", "[tiling][pointer]") {
    PlaceOptions opt;
    opt.row_gap = 1;
    const Layout l = three_panes();
    const Placement p = place(l, AREA, opt);
    Rect r3{};
    for (const Placed& x : p.panes)
        if (x.pane == 3) r3 = x.rect;
    auto hit = edge_at(p, AREA, 60, r3.y - 1, opt);
    REQUIRE(hit);
    CHECK(hit->pane == 3);
    CHECK_FALSE(edge_at(p, AREA, 60, r3.y, opt));
}

TEST_CASE("動かさずに離すとクリックで、押した位置の枠が返る", "[tiling][pointer]") {
    Session s;
    s.press(10, 5).release(10, 5);
    REQUIRE(s.last.clicked);
    CHECK(*s.last.clicked == 1);
    CHECK_FALSE(s.state.pressed);

    s.press(60, 12).release(60, 12); // 見出し(取っ手)でも、動かさなければクリック
    REQUIRE(s.last.clicked);
    CHECK(*s.last.clicked == 3);

    s.press(40, 5).release(40, 5); // 縦線の上には枠が無い
    CHECK_FALSE(s.last.clicked);
}

TEST_CASE("縦の境界をドラッグすると、ポインタに付いてくる", "[tiling][pointer]") {
    Session s;
    s.press(40, 5);
    CHECK(dragging(s.state));
    s.motion(45, 5);
    CHECK(rect_of(s.layout, 1).w == 45);
    s.motion(38, 7); // 縦の動きは効かない
    CHECK(rect_of(s.layout, 1).w == 38);
    s.release(43, 5);
    CHECK(rect_of(s.layout, 1).w == 43);
    CHECK_FALSE(s.last.clicked);
    CHECK_FALSE(dragging(s.state));
}

TEST_CASE("限界で止まっても、戻せばポインタの位置に戻る", "[tiling][pointer]") {
    Session s;
    s.press(40, 5).motion(200, 5);
    const int clamped = rect_of(s.layout, 1).w;
    CHECK(clamped < 81);
    CHECK(rect_of(s.layout, 2).w >= 1);
    s.motion(45, 5);
    CHECK(rect_of(s.layout, 1).w == 45);
}

TEST_CASE("上下の境界は見出しの行をつかんで動かす", "[tiling][pointer]") {
    Session s;
    s.press(60, 12).motion(60, 8).release(60, 8);
    CHECK(rect_of(s.layout, 3).y == 8);
    CHECK(rect_of(s.layout, 2).h == 8);
}

TEST_CASE("枠の中を押して動かしても何も起きない", "[tiling][pointer]") {
    Session s;
    const Layout before = s.layout;
    s.press(10, 5);
    CHECK_FALSE(dragging(s.state));
    s.motion(20, 5).release(20, 5);
    CHECK(rect_of(s.layout, 1).w == rect_of(before, 1).w);
    CHECK_FALSE(s.last.clicked);
}

TEST_CASE("押していない間の移動と離しは無視する", "[tiling][pointer]") {
    Session s;
    s.motion(45, 5);
    CHECK(rect_of(s.layout, 1).w == 40);
    s.release(10, 5);
    CHECK_FALSE(s.last.clicked);
}
