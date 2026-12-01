#include "tiling/editor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace tiling;

namespace {

    constexpr Rect AREA{0, 0, 81, 24};

    struct Session {
        Layout layout = make_layout();
        EditorState state;
        EditResult last{};

        Session& press(EditInput in) {
            last = edit(layout, state, in, AREA);
            layout = last.layout;
            state = last.state;
            return *this;
        }
    };

    int width_of(const Layout& l, PaneId pane) {
        for (const Placed& p : place(l, AREA).panes)
            if (p.pane == pane) return p.rect.w;
        return -1;
    }

} // namespace

TEST_CASE("追加は向きを選ぶとその側に枠ができ、選択が移る", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add);
    CHECK(s.state.mode == EditMode::ChooseSide);
    s.press(EditInput::Right);
    CHECK(s.state.mode == EditMode::Select);
    CHECK(s.last.created == PaneId{2});
    CHECK(s.state.focus == 2);
    CHECK(panes(s.layout) == std::vector<PaneId>{1, 2});
}

TEST_CASE("追加は取り消せる", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Cancel);
    CHECK(s.state.mode == EditMode::Select);
    CHECK(panes(s.layout).size() == 1);
}

TEST_CASE("矢印で隣の枠を選ぶ", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Right); // 1 | 2、選択は 2
    s.press(EditInput::Left);
    CHECK(s.state.focus == 1);
    s.press(EditInput::Left); // 端なのでそのまま
    CHECK(s.state.focus == 1);
}

TEST_CASE("閉じると、その場所を引き継いだ枠が選ばれる。最後の 1 つは閉じない", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Right); // 1 | 2
    s.press(EditInput::Add).press(EditInput::Down);  // 1 | 2 / 3、選択は 3
    s.press(EditInput::Close);
    CHECK(s.last.closed == PaneId{3});
    CHECK(s.state.focus == 2);
    s.press(EditInput::Close);
    CHECK(s.state.focus == 1);
    s.press(EditInput::Close);
    CHECK_FALSE(s.last.closed.has_value());
    CHECK(panes(s.layout) == std::vector<PaneId>{1});
}

TEST_CASE("移動は矢印の向きの隣と入れ替え、選んだ枠に付いていく", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Right); // 1 | 2、選択は 2
    s.press(EditInput::Move);
    CHECK(s.state.mode == EditMode::Move);
    s.press(EditInput::Left);
    CHECK(panes(s.layout) == std::vector<PaneId>{2, 1});
    CHECK(s.state.focus == 2);
    s.press(EditInput::Confirm);
    CHECK(s.state.mode == EditMode::Select);
}

TEST_CASE("枠が 1 つなら移動にも境界の調整にも入らない", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Move);
    CHECK(s.state.mode == EditMode::Select);
    s.press(EditInput::Resize);
    CHECK(s.state.mode == EditMode::Select);
}

TEST_CASE("境界は辺を選んでから動かす", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Right); // 1 | 2、選択は 2
    s.press(EditInput::Resize);
    CHECK(s.state.mode == EditMode::ChooseEdge);
    CHECK(s.state.edge == Direction::Left); // 前回の辺(右)が無いので、ある辺から
    s.press(EditInput::Up);                 // 上は境界ではないので選べない
    CHECK(s.state.edge == Direction::Left);
    s.press(EditInput::Confirm);
    CHECK(s.state.mode == EditMode::MoveEdge);

    const int before = width_of(s.layout, 2);
    s.press(EditInput::Left); // 左辺を左へ = 広がる
    CHECK(width_of(s.layout, 2) == before + 1);
    s.press(EditInput::Right).press(EditInput::Right);
    CHECK(width_of(s.layout, 2) == before - 1);
    s.press(EditInput::Up); // 辺と直交する矢印は無視
    CHECK(width_of(s.layout, 2) == before - 1);
    s.press(EditInput::Confirm);
    CHECK(s.state.mode == EditMode::Select);
}

TEST_CASE("次に境界を選ぶときは前回の辺から始まる", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Down);  // 1 / 2、選択は 2
    s.press(EditInput::Add).press(EditInput::Right); // 1 / (2 | 3)、選択は 3
    s.press(EditInput::Resize);
    s.press(EditInput::Up).press(EditInput::Confirm).press(EditInput::Confirm);
    CHECK(s.state.last_edge == Direction::Up);
    s.press(EditInput::Resize);
    CHECK(s.state.edge == Direction::Up);
}

TEST_CASE("Select で確定か取り消しをするとレイアウトモードを抜ける", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Cancel);
    CHECK(s.last.finished);
    s.press(EditInput::Add);
    CHECK_FALSE(s.last.finished);
}

TEST_CASE("選択中の枠が無くなっていたら先頭の枠へ寄せる", "[tiling][editor]") {
    Session s;
    s.press(EditInput::Add).press(EditInput::Right);
    s.state.focus = 99;
    s.state.mode = EditMode::MoveEdge;
    s.press(EditInput::Up); // 1 の上には何も無いので、寄せた先のまま
    CHECK(s.state.focus == 1);
    CHECK(s.state.mode == EditMode::Select);
}

TEST_CASE("いま効く入力は状態で変わる", "[tiling][editor]") {
    const Layout one = make_layout();
    EditorState st;
    auto in = available_inputs(one, st);
    CHECK(std::find(in.begin(), in.end(), EditInput::Close) == in.end());
    CHECK(std::find(in.begin(), in.end(), EditInput::Add) != in.end());

    auto two = split(one, 1, Direction::Right)->layout;
    in = available_inputs(two, st);
    CHECK(std::find(in.begin(), in.end(), EditInput::Resize) != in.end());

    st.mode = EditMode::MoveEdge;
    in = available_inputs(two, st);
    CHECK(std::find(in.begin(), in.end(), EditInput::Add) == in.end());
}
