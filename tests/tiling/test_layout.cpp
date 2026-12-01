#include "tiling/layout.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace tiling;

namespace {

    Rect rect_of(const Placement& p, PaneId pane) {
        for (const Placed& x : p.panes)
            if (x.pane == pane) return x.rect;
        FAIL("pane not placed");
        return {};
    }

    bool same(Rect a, Rect b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

    // 1 | 2 / 3   (左に 1、右を上下に 2 と 3)
    Layout three_panes() {
        auto a = split(make_layout(), 1, Direction::Right);
        REQUIRE(a);
        auto b = split(a->layout, a->created, Direction::Down);
        REQUIRE(b);
        return b->layout;
    }

} // namespace

TEST_CASE("最初は枠 1 つで、画面全体を受け持つ", "[tiling]") {
    const Layout l = make_layout();
    CHECK(panes(l) == std::vector<PaneId>{1});
    const Placement p = place(l, {0, 0, 80, 24});
    REQUIRE(p.panes.size() == 1);
    CHECK(same(p.panes[0].rect, {0, 0, 80, 24}));
    CHECK(p.separators.empty());
}

TEST_CASE("右に割ると、新しい枠が右に来て間に縦の境界線が入る", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Right);
    REQUIRE(r);
    CHECK(r->created == 2);
    CHECK(panes(r->layout) == std::vector<PaneId>{1, 2});

    const Placement p = place(r->layout, {0, 0, 81, 24});
    CHECK(same(rect_of(p, 1), {0, 0, 40, 24}));
    CHECK(same(rect_of(p, 2), {41, 0, 40, 24}));
    REQUIRE(p.separators.size() == 1);
    CHECK(p.separators[0].axis == Axis::Row);
    CHECK(p.separators[0].x == 40);
    CHECK(p.separators[0].length == 24);
}

TEST_CASE("左・上に割ると、新しい枠が先に来る", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Up);
    REQUIRE(r);
    CHECK(panes(r->layout) == std::vector<PaneId>{2, 1});
    const Placement p = place(r->layout, {0, 0, 80, 20});
    CHECK(same(rect_of(p, 2), {0, 0, 80, 10}));
    CHECK(same(rect_of(p, 1), {0, 10, 80, 10}));
    CHECK(p.separators.empty()); // row_gap は既定で 0
}

TEST_CASE("枠の番号は使い回さない", "[tiling]") {
    auto a = split(make_layout(), 1, Direction::Right);
    auto b = close(a->layout, 2);
    REQUIRE(b);
    auto c = split(*b, 1, Direction::Right);
    REQUIRE(c);
    CHECK(c->created == 3);
}

TEST_CASE("閉じると兄弟が場所を引き継ぐ。最後の 1 つは閉じられない", "[tiling]") {
    const Layout l = three_panes();
    auto a = close(l, 2);
    REQUIRE(a);
    CHECK(panes(*a) == std::vector<PaneId>{1, 3});
    const Placement p = place(*a, {0, 0, 81, 24});
    CHECK(same(rect_of(p, 3), {41, 0, 40, 24}));

    auto b = close(*a, 1);
    REQUIRE(b);
    CHECK(panes(*b) == std::vector<PaneId>{3});
    CHECK_FALSE(close(*b, 3).has_value());
    CHECK_FALSE(close(*b, 99).has_value());
}

TEST_CASE("入れ替えは位置だけを入れ替え、大きさは場所に残る", "[tiling]") {
    const Layout l = three_panes();
    auto s = swap(l, 1, 3);
    REQUIRE(s);
    const Placement before = place(l, {0, 0, 81, 24});
    const Placement after = place(*s, {0, 0, 81, 24});
    CHECK(same(rect_of(after, 3), rect_of(before, 1)));
    CHECK(same(rect_of(after, 1), rect_of(before, 3)));
    CHECK_FALSE(swap(l, 1, 99).has_value());
}

TEST_CASE("元の Layout は操作で変わらない", "[tiling]") {
    const Layout l = three_panes();
    const auto before = panes(l);
    (void)close(l, 2);
    (void)split(l, 1, Direction::Down);
    (void)swap(l, 1, 2);
    CHECK(panes(l) == before);
}

TEST_CASE("隣の枠は画面上の位置で選ぶ", "[tiling]") {
    const Layout l = three_panes();
    const Placement p = place(l, {0, 0, 81, 24});

    CHECK(neighbor(p, 1, Direction::Right) == PaneId{2}); // 2 と 3 は同じ重なり -> 上の 2
    CHECK(neighbor(p, 2, Direction::Left) == PaneId{1});
    CHECK(neighbor(p, 3, Direction::Left) == PaneId{1});
    CHECK(neighbor(p, 2, Direction::Down) == PaneId{3});
    CHECK(neighbor(p, 3, Direction::Up) == PaneId{2});
    CHECK_FALSE(neighbor(p, 1, Direction::Left).has_value());
    CHECK_FALSE(neighbor(p, 1, Direction::Up).has_value());
    CHECK_FALSE(neighbor(p, 99, Direction::Up).has_value());
}

TEST_CASE("隣の枠は重なりが大きいほうを選ぶ", "[tiling]") {
    // 1 | 2 / 3 で 2 を小さくすると、1 の右隣は大きく重なる 3 になる。
    Layout l = three_panes();
    auto m = move_edge(l, 2, Direction::Down, -6, {0, 0, 81, 24});
    REQUIRE(m);
    const Placement p = place(*m, {0, 0, 81, 24});
    CHECK(rect_of(p, 2).h == 6);
    CHECK(neighbor(p, 1, Direction::Right) == PaneId{3});
}

TEST_CASE("画面の端の辺は動かせない", "[tiling]") {
    const Layout l = three_panes();
    CHECK(has_edge(l, 1, Direction::Right));
    CHECK_FALSE(has_edge(l, 1, Direction::Left));
    CHECK_FALSE(has_edge(l, 1, Direction::Up));
    CHECK_FALSE(has_edge(l, 1, Direction::Down));
    CHECK(has_edge(l, 2, Direction::Left));  // 祖先の Row 分割
    CHECK(has_edge(l, 2, Direction::Down));
    CHECK_FALSE(has_edge(l, 2, Direction::Up));
    CHECK(has_edge(l, 3, Direction::Up));
    CHECK(has_edge(l, 3, Direction::Left));
    CHECK_FALSE(move_edge(l, 1, Direction::Left, 1, {0, 0, 81, 24}).has_value());
}

TEST_CASE("辺を動かすとちょうどそのセル数だけ動く", "[tiling]") {
    const Layout l = three_panes();
    const Rect area{0, 0, 81, 24};

    auto grow = move_edge(l, 1, Direction::Right, 5, area);
    REQUIRE(grow);
    CHECK(rect_of(place(*grow, area), 1).w == 45);
    CHECK(rect_of(place(*grow, area), 2).w == 35);

    // 右の枠の左辺を外へ = 境界が左へ = 左の枠が縮む
    auto other = move_edge(l, 3, Direction::Left, 5, area);
    REQUIRE(other);
    CHECK(rect_of(place(*other, area), 1).w == 35);

    auto shrink = move_edge(l, 1, Direction::Right, -3, area);
    REQUIRE(shrink);
    CHECK(rect_of(place(*shrink, area), 1).w == 37);
}

TEST_CASE("辺を動かしても最小の大きさは守られる", "[tiling]") {
    const Layout l = three_panes();
    const Rect area{0, 0, 81, 24};
    PlaceOptions opt;
    opt.min_width = 10;
    opt.min_height = 3;

    auto far = move_edge(l, 1, Direction::Right, 1000, area, opt);
    REQUIRE(far);
    CHECK(rect_of(place(*far, area, opt), 2).w == 10);

    auto up = move_edge(l, 2, Direction::Down, -1000, area, opt);
    REQUIRE(up);
    CHECK(rect_of(place(*up, area, opt), 2).h == 3);
}

TEST_CASE("最小の大きさは入れ子の奥まで見る", "[tiling]") {
    // 上下に 3 段積んだ列の隣を極端に広げても、3 段がそれぞれ最小を保つ。
    auto a = split(make_layout(), 1, Direction::Down);
    auto b = split(a->layout, 2, Direction::Down);
    auto c = split(b->layout, 1, Direction::Up);
    REQUIRE(c);
    PlaceOptions opt;
    opt.min_height = 4;
    auto squeezed = move_edge(c->layout, 1, Direction::Down, 1000, {0, 0, 80, 24}, opt);
    REQUIRE(squeezed);
    const Placement p = place(*squeezed, {0, 0, 80, 24}, opt);
    for (const Placed& x : p.panes) CHECK(x.rect.h >= 4);
}

TEST_CASE("端末の大きさが変わっても比率は保たれる", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Right);
    auto m = move_edge(r->layout, 1, Direction::Right, 20, {0, 0, 101, 24});
    REQUIRE(m);
    const Placement big = place(*m, {0, 0, 201, 24});
    CHECK(rect_of(big, 1).w == 140); // 70/100 -> 140/200
}

TEST_CASE("小さすぎる領域でも負の大きさは出さない", "[tiling]") {
    const Layout l = three_panes();
    const Placement p = place(l, {0, 0, 2, 1});
    for (const Placed& x : p.panes) {
        CHECK(x.rect.w >= 0);
        CHECK(x.rect.h >= 0);
    }
    CHECK(place(l, {0, 0, -5, -5}).panes.size() == 3);
}

TEST_CASE("保存形式は往復する", "[tiling]") {
    const Layout l = three_panes();
    auto m = move_edge(l, 1, Direction::Right, 10, {0, 0, 81, 24});
    REQUIRE(m);
    const std::string text = to_text(*m, [](PaneId id) { return "v" + std::to_string(id); });
    CHECK(text == "(row 0.6250 v1 (col 0.5000 v2 v3))");

    auto parsed = from_text(text);
    REQUIRE(parsed);
    REQUIRE(parsed->labels.size() == 3);
    CHECK(parsed->labels[0].second == "v1");
    CHECK(parsed->labels[2].second == "v3");
    CHECK(panes(parsed->layout) == std::vector<PaneId>{1, 2, 3});
    CHECK(parsed->layout.next_id == 4);

    const Rect area{0, 0, 81, 24};
    const Placement a = place(*m, area);
    const Placement b = place(parsed->layout, area);
    for (std::size_t i = 0; i < a.panes.size(); ++i) CHECK(same(a.panes[i].rect, b.panes[i].rect));
}

TEST_CASE("壊れた保存形式は読まない", "[tiling]") {
    CHECK(from_text("scope").has_value());
    CHECK(from_text("  (col 0.3\n a b )\n").has_value());
    CHECK_FALSE(from_text("").has_value());
    CHECK_FALSE(from_text("(row 0.5 a)").has_value());
    CHECK_FALSE(from_text("(row 0.5 a b c)").has_value());
    CHECK_FALSE(from_text("(row 1.5 a b)").has_value());
    CHECK_FALSE(from_text("(row 0 a b)").has_value());
    CHECK_FALSE(from_text("(row x a b)").has_value());
    CHECK_FALSE(from_text("(diag 0.5 a b)").has_value());
    CHECK_FALSE(from_text("(row 0.5 a b").has_value());
    CHECK_FALSE(from_text("a b").has_value());
    // 深すぎる入れ子はスタックを食い潰す前に断る
    std::string deep;
    for (int i = 0; i < 200; ++i) deep += "(row 0.5 a ";
    deep += "a";
    for (int i = 0; i < 200; ++i) deep += ")";
    CHECK_FALSE(from_text(deep).has_value());
}

TEST_CASE("セル数を固定した枠は端末が大きくなっても大きくならない", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Down); // 上 1 / 下 2
    auto fixed = fix_size(r->layout, 1, 3);
    REQUIRE(fixed);
    CHECK(rect_of(place(*fixed, {0, 0, 80, 24}), 1).h == 3);
    CHECK(rect_of(place(*fixed, {0, 0, 80, 50}), 1).h == 3);
    CHECK(rect_of(place(*fixed, {0, 0, 80, 50}), 2).h == 47);

    // 下側を固定
    auto bottom = fix_size(r->layout, 2, 5);
    REQUIRE(bottom);
    CHECK(rect_of(place(*bottom, {0, 0, 80, 50}), 2).h == 5);

    CHECK_FALSE(fix_size(make_layout(), 1, 3).has_value()); // 根は固定できない
    CHECK_FALSE(fix_size(r->layout, 1, 0).has_value());
}

TEST_CASE("固定の枠の向きとセル数を読める", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Down);
    auto fixed = fix_size(r->layout, 1, 3);
    auto f = fixed_size(*fixed, 1);
    REQUIRE(f);
    CHECK(f->axis == Axis::Column);
    CHECK(f->cells == 3);
    CHECK_FALSE(fixed_size(*fixed, 2)); // 固定されているのは兄弟の側
    CHECK_FALSE(fixed_size(r->layout, 1)); // 割合
    CHECK_FALSE(fixed_size(make_layout(), 1)); // 根

    auto side = split(make_layout(), 1, Direction::Right);
    auto right = fix_size(side->layout, side->created, 20);
    REQUIRE(fixed_size(*right, side->created));
    CHECK(fixed_size(*right, side->created)->axis == Axis::Row);
}

TEST_CASE("固定の枠も辺を動かせて、固定のまま大きさが変わる", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Down);
    auto fixed = fix_size(r->layout, 1, 3);
    auto moved = move_edge(*fixed, 1, Direction::Down, 2, {0, 0, 80, 24});
    REQUIRE(moved);
    CHECK(moved->root.mode == SizeMode::FirstCells);
    CHECK(rect_of(place(*moved, {0, 0, 80, 60}), 1).h == 5);

    auto bottom = fix_size(r->layout, 2, 5);
    auto grown = move_edge(*bottom, 2, Direction::Up, 3, {0, 0, 80, 24});
    REQUIRE(grown);
    CHECK(rect_of(place(*grown, {0, 0, 80, 60}), 2).h == 8);
}

TEST_CASE("固定の枠も最小の大きさに負ける", "[tiling]") {
    auto r = split(make_layout(), 1, Direction::Down);
    auto fixed = fix_size(r->layout, 1, 30);
    PlaceOptions opt;
    opt.min_height = 2;
    const Placement p = place(*fixed, {0, 0, 80, 10}, opt);
    CHECK(rect_of(p, 1).h == 8);
    CHECK(rect_of(p, 2).h == 2);
}

TEST_CASE("固定の大きさも保存形式で往復する", "[tiling]") {
    auto a = split(make_layout(), 1, Direction::Down);
    auto b = split(a->layout, 2, Direction::Right);
    auto c = fix_size(b->layout, 1, 3);
    auto d = fix_size(*c, 3, 20);
    REQUIRE(d);
    const std::string text = to_text(*d, [](PaneId id) { return "p" + std::to_string(id); });
    CHECK(text == "(col 3 p1 (row -20 p2 p3))");
    auto parsed = from_text(text);
    REQUIRE(parsed);
    CHECK(to_text(parsed->layout, [&](PaneId id) { return parsed->labels[id - 1].second; }) == text);
    CHECK_FALSE(from_text("(col 0 a b)").has_value());
    CHECK_FALSE(from_text("(col 3x a b)").has_value());
    CHECK_FALSE(from_text("(col 99999999999 a b)").has_value());
}

TEST_CASE("全体の外側に枠を足せる", "[tiling]") {
    const Layout l = three_panes();
    const SplitResult r = split_root(l, Direction::Down);
    CHECK(r.created == 4);
    CHECK(panes(r.layout) == std::vector<PaneId>{1, 2, 3, 4});
    const Placement p = place(r.layout, {0, 0, 81, 24});
    CHECK(same(rect_of(p, 4), {0, 12, 81, 12})); // 画面幅いっぱい

    const SplitResult top = split_root(make_layout(), Direction::Up);
    CHECK(panes(top.layout) == std::vector<PaneId>{2, 1});
}

TEST_CASE("座標から枠を引ける。境界線の上は無し", "[tiling]") {
    const Placement p = place(three_panes(), {0, 0, 81, 24});
    CHECK(pane_at(p, 0, 0) == PaneId{1});
    CHECK(pane_at(p, 39, 23) == PaneId{1});
    CHECK_FALSE(pane_at(p, 40, 5).has_value()); // 縦の境界線
    CHECK(pane_at(p, 41, 11) == PaneId{2});
    CHECK(pane_at(p, 41, 12) == PaneId{3});
    CHECK_FALSE(pane_at(p, 81, 0).has_value());
    CHECK_FALSE(pane_at(p, -1, 0).has_value());
}
