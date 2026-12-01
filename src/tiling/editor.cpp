#include "tiling/editor.h"

#include <algorithm>
#include <array>

namespace tiling {

    namespace {

        std::optional<Direction> direction_of(EditInput in) {
            switch (in) {
                case EditInput::Left: return Direction::Left;
                case EditInput::Right: return Direction::Right;
                case EditInput::Up: return Direction::Up;
                case EditInput::Down: return Direction::Down;
                default: return std::nullopt;
            }
        }

        bool horizontal(Direction d) { return d == Direction::Left || d == Direction::Right; }

        constexpr std::array<Direction, 4> EDGE_ORDER = {Direction::Right, Direction::Down, Direction::Left,
                                                         Direction::Up};

        std::optional<Direction> first_edge(const Layout& layout, PaneId pane, Direction preferred) {
            if (has_edge(layout, pane, preferred)) return preferred;
            for (Direction d : EDGE_ORDER)
                if (has_edge(layout, pane, d)) return d;
            return std::nullopt;
        }

        Rect rect_of(const Placement& p, PaneId pane) {
            for (const Placed& x : p.panes)
                if (x.pane == pane) return x.rect;
            return {};
        }

    } // namespace

    PaneId focus_after_close(const Placement& after, Rect closed_rect, PaneId fallback) {
        if (auto p = pane_at(after, closed_rect.x, closed_rect.y)) return *p;
        if (!after.panes.empty()) return after.panes.front().pane;
        return fallback;
    }

    EditResult edit(const Layout& layout, const EditorState& state, EditInput input, Rect area, const PlaceOptions& opt) {
        EditResult r;
        r.layout = layout;
        r.state = state;
        // 選択中の枠が消えていたら(外から閉じられた等)、先頭の枠へ寄せる。
        if (!contains(layout, r.state.focus)) {
            r.state.focus = panes(layout).front();
            r.state.mode = EditMode::Select;
        }
        const PaneId focus = r.state.focus;
        const auto dir = direction_of(input);

        switch (r.state.mode) {
            case EditMode::Select: {
                if (dir) {
                    if (auto n = neighbor(place(layout, area, opt), focus, *dir)) r.state.focus = *n;
                } else if (input == EditInput::Add) {
                    r.state.mode = EditMode::ChooseSide;
                } else if (input == EditInput::Close) {
                    const Rect old = rect_of(place(layout, area, opt), focus);
                    if (auto closed = close(layout, focus)) {
                        r.layout = std::move(*closed);
                        r.closed = focus;
                        r.state.focus = focus_after_close(place(r.layout, area, opt), old, panes(r.layout).front());
                    }
                } else if (input == EditInput::Move) {
                    if (panes(layout).size() > 1) r.state.mode = EditMode::Move;
                } else if (input == EditInput::Resize) {
                    if (auto e = first_edge(layout, focus, r.state.last_edge)) {
                        r.state.edge = *e;
                        r.state.mode = EditMode::ChooseEdge;
                    }
                } else if (input == EditInput::Confirm || input == EditInput::Cancel) {
                    r.finished = true;
                }
                break;
            }
            case EditMode::ChooseSide: {
                if (dir) {
                    if (auto s = split(layout, focus, *dir)) {
                        r.layout = std::move(s->layout);
                        r.created = s->created;
                        r.state.focus = s->created;
                    }
                    r.state.mode = EditMode::Select;
                } else if (input == EditInput::Cancel || input == EditInput::Confirm) {
                    r.state.mode = EditMode::Select;
                }
                break;
            }
            case EditMode::Move: {
                if (dir) {
                    if (auto n = neighbor(place(layout, area, opt), focus, *dir)) {
                        if (auto s = swap(layout, focus, *n)) r.layout = std::move(*s);
                    }
                } else if (input == EditInput::Cancel || input == EditInput::Confirm) {
                    r.state.mode = EditMode::Select;
                }
                break;
            }
            case EditMode::ChooseEdge: {
                if (dir) {
                    if (has_edge(layout, focus, *dir)) r.state.edge = *dir;
                } else if (input == EditInput::Confirm) {
                    r.state.last_edge = r.state.edge;
                    r.state.mode = EditMode::MoveEdge;
                } else if (input == EditInput::Cancel) {
                    r.state.mode = EditMode::Select;
                }
                break;
            }
            case EditMode::MoveEdge: {
                const Direction edge = r.state.edge;
                if (dir && horizontal(*dir) == horizontal(edge)) {
                    // 辺と同じ向きの矢印なら外へ(広げる)、逆なら内へ(狭める)。
                    const int cells = *dir == edge ? 1 : -1;
                    if (auto m = move_edge(layout, focus, edge, cells, area, opt)) r.layout = std::move(*m);
                } else if (input == EditInput::Cancel || input == EditInput::Confirm) {
                    r.state.mode = EditMode::Select;
                }
                break;
            }
        }
        return r;
    }

    std::vector<EditInput> available_inputs(const Layout& layout, const EditorState& state) {
        using I = EditInput;
        const bool many = panes(layout).size() > 1;
        switch (state.mode) {
            case EditMode::Select: {
                std::vector<I> v;
                if (many) v.push_back(I::Left); // 矢印(代表として Left だけ載せる)
                v.push_back(I::Add);
                if (many) {
                    v.push_back(I::Close);
                    v.push_back(I::Move);
                    v.push_back(I::Resize);
                }
                v.push_back(I::Confirm);
                return v;
            }
            case EditMode::ChooseSide: return {I::Left, I::Cancel};
            case EditMode::Move: return {I::Left, I::Confirm};
            case EditMode::ChooseEdge: return {I::Left, I::Confirm, I::Cancel};
            case EditMode::MoveEdge: return {I::Left, I::Confirm};
        }
        return {};
    }

} // namespace tiling
