#include "tiling/pointer.h"

namespace tiling {

    namespace {

        // 取っ手の範囲。gap があればその列(行)、無ければ枠の先頭の 1 列(行)。
        bool on_handle(int p, int start, int gap) {
            if (gap > 0) return p >= start - gap && p < start;
            return p == start;
        }

        bool within(int p, int start, int len) { return p >= start && p < start + len; }

        // つかんだ位置からの移動量を、辺を外へ動かすセル数に直す。
        int outward_cells(Direction edge, int dx, int dy) {
            switch (edge) {
                case Direction::Left: return -dx;
                case Direction::Right: return dx;
                case Direction::Up: return -dy;
                case Direction::Down: return dy;
            }
            return 0;
        }

        Layout dragged(const PointerState& s, int x, int y, Rect area, const PlaceOptions& opt) {
            const int cells = outward_cells(s.edge->edge, x - s.x, y - s.y);
            if (cells == 0) return s.origin;
            if (auto m = move_edge(s.origin, s.edge->pane, s.edge->edge, cells, area, opt)) return std::move(*m);
            return s.origin;
        }

    } // namespace

    std::optional<EdgeHit> edge_at(const Placement& placement, Rect area, int x, int y, const PlaceOptions& opt) {
        for (const Placed& p : placement.panes) {
            const Rect& r = p.rect;
            if (r.w <= 0 || r.h <= 0) continue;
            if (r.x > area.x && within(y, r.y, r.h) && on_handle(x, r.x, opt.column_gap))
                return EdgeHit{p.pane, Direction::Left};
        }
        for (const Placed& p : placement.panes) {
            const Rect& r = p.rect;
            if (r.w <= 0 || r.h <= 0) continue;
            if (r.y > area.y && within(x, r.x, r.w) && on_handle(y, r.y, opt.row_gap))
                return EdgeHit{p.pane, Direction::Up};
        }
        return std::nullopt;
    }

    PointerResult pointer(const Layout& layout,
                          const PointerState& state,
                          PointerAction action,
                          int x,
                          int y,
                          Rect area,
                          const PlaceOptions& opt) {
        PointerResult r;
        r.layout = layout;
        r.state = state;

        if (action == PointerAction::Press) {
            r.state = PointerState{};
            r.state.pressed = true;
            r.state.x = x;
            r.state.y = y;
            auto hit = edge_at(place(layout, area, opt), area, x, y, opt);
            if (hit && has_edge(layout, hit->pane, hit->edge)) r.state.edge = hit;
            r.state.origin = layout;
            return r;
        }

        if (!state.pressed) return r; // 押していない間の移動(と、押した記録の無い離し)は無視

        r.state.moved = state.moved || x != state.x || y != state.y;
        if (r.state.edge && r.state.moved) r.layout = dragged(r.state, x, y, area, opt);

        if (action == PointerAction::Release) {
            if (!r.state.moved) r.clicked = pane_at(place(r.layout, area, opt), state.x, state.y);
            r.state = PointerState{};
        }
        return r;
    }

} // namespace tiling
