#include "tiling/layout.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <climits>

namespace tiling {

    namespace {

        // 根から葉までの子の番号の並び。Node* を持ち回さないのは、コピーした木の上で
        // 同じ場所を指し直せるようにするため。
        using Path = std::vector<int>;

        bool find_path(const Node& node, PaneId pane, Path& path) {
            if (node.is_leaf()) return node.pane == pane;
            for (int i = 0; i < 2; ++i) {
                path.push_back(i);
                if (find_path(node.children[static_cast<std::size_t>(i)], pane, path)) return true;
                path.pop_back();
            }
            return false;
        }

        Node& node_at(Node& root, const Path& path, std::size_t depth) {
            Node* n = &root;
            for (std::size_t i = 0; i < depth; ++i) n = &n->children[static_cast<std::size_t>(path[i])];
            return *n;
        }

        const Node& node_at(const Node& root, const Path& path, std::size_t depth) {
            const Node* n = &root;
            for (std::size_t i = 0; i < depth; ++i) n = &n->children[static_cast<std::size_t>(path[i])];
            return *n;
        }

        void collect_panes(const Node& node, std::vector<PaneId>& out) {
            if (node.is_leaf()) {
                out.push_back(node.pane);
                return;
            }
            for (const Node& c : node.children) collect_panes(c, out);
        }

        Axis axis_of(Direction d) {
            return (d == Direction::Left || d == Direction::Right) ? Axis::Row : Axis::Column;
        }

        // 右・下は 1 つ目の子の外側の辺、左・上は 2 つ目の子の外側の辺が境界になる。
        int child_owning_edge(Direction edge) {
            return (edge == Direction::Right || edge == Direction::Down) ? 0 : 1;
        }

        struct MinSize {
            int w = 0;
            int h = 0;
        };

        MinSize min_size(const Node& node, const PlaceOptions& opt) {
            if (node.is_leaf()) return {opt.min_width, opt.min_height};
            const MinSize a = min_size(node.children[0], opt);
            const MinSize b = min_size(node.children[1], opt);
            if (node.axis == Axis::Row) return {a.w + opt.column_gap + b.w, std::max(a.h, b.h)};
            return {std::max(a.w, b.w), a.h + opt.row_gap + b.h};
        }

        // 1 つの節を 2 つの矩形に割る。place と move_edge で同じ計算を使うこと
        // (別々に書くと、動かした辺と描いた境界が 1 セルずれる)。
        struct Division {
            Rect first;
            Rect second;
            int extent = 0; // 1 つ目の子の幅(Row)/高さ(Column)
            int avail = 0;  // 隙間を除いた、2 つで分け合う長さ
            int gap = 0;    // 実際に空けた隙間
            int lo = 0;     // extent の下限(1 つ目の子の最小)
            int hi = 0;     // extent の上限(2 つ目の子の最小を残す)
        };

        Division divide(const Node& node, Rect r, const PlaceOptions& opt) {
            Division d;
            const bool row = node.axis == Axis::Row;
            const int total = row ? r.w : r.h;
            d.gap = std::clamp(row ? opt.column_gap : opt.row_gap, 0, std::max(0, total));
            d.avail = std::max(0, total - d.gap);

            const MinSize ma = min_size(node.children[0], opt);
            const MinSize mb = min_size(node.children[1], opt);
            d.lo = row ? ma.w : ma.h;
            d.hi = d.avail - (row ? mb.w : mb.h);

            int extent = 0;
            switch (node.mode) {
                case SizeMode::Ratio: extent = static_cast<int>(std::lround(d.avail * node.ratio)); break;
                case SizeMode::FirstCells: extent = node.cells; break;
                case SizeMode::SecondCells: extent = d.avail - node.cells; break;
            }
            if (d.lo <= d.hi) {
                extent = std::clamp(extent, d.lo, d.hi);
            } else {
                // 両方の最小を満たせない。せめて範囲内には収める。
                extent = std::clamp(extent, 0, d.avail);
            }
            d.extent = extent;

            if (row) {
                d.first = {r.x, r.y, extent, r.h};
                d.second = {r.x + extent + d.gap, r.y, d.avail - extent, r.h};
            } else {
                d.first = {r.x, r.y, r.w, extent};
                d.second = {r.x, r.y + extent + d.gap, r.w, d.avail - extent};
            }
            return d;
        }

        void place_node(const Node& node, Rect r, const PlaceOptions& opt, Placement& out) {
            if (node.is_leaf()) {
                out.panes.push_back({node.pane, r});
                return;
            }
            const Division d = divide(node, r, opt);
            if (d.gap > 0) {
                if (node.axis == Axis::Row) {
                    out.separators.push_back({Axis::Row, r.x + d.extent, r.y, r.h});
                } else {
                    out.separators.push_back({Axis::Column, r.x, r.y + d.extent, r.w});
                }
            }
            place_node(node.children[0], d.first, opt, out);
            place_node(node.children[1], d.second, opt, out);
        }

        // path の depth 段目にある節の矩形。
        Rect rect_at(const Node& root, const Path& path, std::size_t depth, Rect area, const PlaceOptions& opt) {
            const Node* n = &root;
            Rect r = area;
            for (std::size_t i = 0; i < depth; ++i) {
                const Division d = divide(*n, r, opt);
                r = path[i] == 0 ? d.first : d.second;
                n = &n->children[static_cast<std::size_t>(path[i])];
            }
            return r;
        }

        // pane の edge を受け持つ祖先の深さ(path の何段目か)。無ければ nullopt。
        std::optional<std::size_t> edge_owner(const Node& root, const Path& path, Direction edge) {
            const Axis axis = axis_of(edge);
            const int child = child_owning_edge(edge);
            for (std::size_t depth = path.size(); depth-- > 0;) {
                const Node& n = node_at(root, path, depth);
                if (n.axis == axis && path[depth] == child) return depth;
            }
            return std::nullopt;
        }

        // ---- 保存形式の読み取り ----

        constexpr int MAX_DEPTH = 64; // 壊れた/悪意のあるファイルでスタックを食い潰さないため
        constexpr int MAX_CELLS = 100000;

        struct Reader {
            std::string_view s;
            std::size_t pos = 0;

            void skip_space() {
                while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r')) ++pos;
            }

            bool eat(char c) {
                skip_space();
                if (pos < s.size() && s[pos] == c) {
                    ++pos;
                    return true;
                }
                return false;
            }

            std::string_view atom() {
                skip_space();
                const std::size_t begin = pos;
                while (pos < s.size()) {
                    const char c = s[pos];
                    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '(' || c == ')') break;
                    ++pos;
                }
                return s.substr(begin, pos - begin);
            }
        };

        bool read_node(Reader& r, int depth, Node& out, ParsedLayout& parsed) {
            if (depth > MAX_DEPTH) return false;
            if (r.eat('(')) {
                const std::string_view kind = r.atom();
                if (kind == "row") out.axis = Axis::Row;
                else if (kind == "col") out.axis = Axis::Column;
                else return false;

                const std::string_view num = r.atom();
                const char* end = num.data() + num.size();
                if (num.find('.') != std::string_view::npos) {
                    double ratio = 0.0;
                    const auto res = std::from_chars(num.data(), end, ratio);
                    if (res.ec != std::errc{} || res.ptr != end) return false;
                    if (!(ratio > 0.0 && ratio < 1.0)) return false;
                    out.mode = SizeMode::Ratio;
                    out.ratio = ratio;
                } else {
                    int cells = 0;
                    const auto res = std::from_chars(num.data(), end, cells);
                    if (res.ec != std::errc{} || res.ptr != end || cells == 0) return false;
                    if (cells > MAX_CELLS || cells < -MAX_CELLS) return false;
                    out.mode = cells > 0 ? SizeMode::FirstCells : SizeMode::SecondCells;
                    out.cells = cells > 0 ? cells : -cells;
                }

                out.children.resize(2);
                if (!read_node(r, depth + 1, out.children[0], parsed)) return false;
                if (!read_node(r, depth + 1, out.children[1], parsed)) return false;
                return r.eat(')');
            }
            const std::string_view label = r.atom();
            if (label.empty()) return false;
            out.pane = static_cast<PaneId>(parsed.labels.size() + 1);
            parsed.labels.emplace_back(out.pane, std::string(label));
            return true;
        }

        void write_node(const Node& node, const std::function<std::string(PaneId)>& label, std::string& out) {
            if (node.is_leaf()) {
                out += label(node.pane);
                return;
            }
            out += node.axis == Axis::Row ? "(row " : "(col ";
            char buf[32];
            std::to_chars_result res{};
            switch (node.mode) {
                case SizeMode::Ratio:
                    res = std::to_chars(buf, buf + sizeof(buf), node.ratio, std::chars_format::fixed, 4);
                    break;
                case SizeMode::FirstCells: res = std::to_chars(buf, buf + sizeof(buf), node.cells); break;
                case SizeMode::SecondCells: res = std::to_chars(buf, buf + sizeof(buf), -node.cells); break;
            }
            out.append(buf, res.ptr);
            out += ' ';
            write_node(node.children[0], label, out);
            out += ' ';
            write_node(node.children[1], label, out);
            out += ')';
        }

    } // namespace

    Layout make_layout() {
        Layout l;
        l.root.pane = 1;
        l.next_id = 2;
        return l;
    }

    std::vector<PaneId> panes(const Layout& layout) {
        std::vector<PaneId> out;
        collect_panes(layout.root, out);
        return out;
    }

    bool contains(const Layout& layout, PaneId pane) {
        Path path;
        return find_path(layout.root, pane, path);
    }

    std::optional<SplitResult> split(const Layout& layout, PaneId target, Direction side) {
        Path path;
        if (!find_path(layout.root, target, path)) return std::nullopt;

        SplitResult res{layout, layout.next_id};
        Node& leaf = node_at(res.layout.root, path, path.size());

        Node old_leaf;
        old_leaf.pane = leaf.pane;
        Node new_leaf;
        new_leaf.pane = res.created;

        leaf.pane = 0;
        leaf.axis = axis_of(side);
        leaf.ratio = 0.5;
        leaf.children.clear();
        if (side == Direction::Left || side == Direction::Up) {
            leaf.children.push_back(new_leaf);
            leaf.children.push_back(old_leaf);
        } else {
            leaf.children.push_back(old_leaf);
            leaf.children.push_back(new_leaf);
        }
        ++res.layout.next_id;
        return res;
    }

    SplitResult split_root(const Layout& layout, Direction side) {
        SplitResult res{layout, layout.next_id};
        Node new_leaf;
        new_leaf.pane = res.created;

        Node root;
        root.axis = axis_of(side);
        root.ratio = 0.5;
        if (side == Direction::Left || side == Direction::Up) {
            root.children.push_back(std::move(new_leaf));
            root.children.push_back(std::move(res.layout.root));
        } else {
            root.children.push_back(std::move(res.layout.root));
            root.children.push_back(std::move(new_leaf));
        }
        res.layout.root = std::move(root);
        ++res.layout.next_id;
        return res;
    }

    std::optional<Layout> close(const Layout& layout, PaneId pane) {
        Path path;
        if (!find_path(layout.root, pane, path)) return std::nullopt;
        if (path.empty()) return std::nullopt; // 最後の 1 つ

        Layout out = layout;
        Node& parent = node_at(out.root, path, path.size() - 1);
        Node sibling = std::move(parent.children[static_cast<std::size_t>(1 - path.back())]);
        parent = std::move(sibling);
        return out;
    }

    std::optional<Layout> swap(const Layout& layout, PaneId a, PaneId b) {
        Path pa;
        Path pb;
        if (!find_path(layout.root, a, pa) || !find_path(layout.root, b, pb)) return std::nullopt;
        Layout out = layout;
        node_at(out.root, pa, pa.size()).pane = b;
        node_at(out.root, pb, pb.size()).pane = a;
        return out;
    }

    Placement place(const Layout& layout, Rect area, const PlaceOptions& opt) {
        Placement out;
        area.w = std::max(0, area.w);
        area.h = std::max(0, area.h);
        place_node(layout.root, area, opt, out);
        return out;
    }

    std::optional<PaneId> neighbor(const Placement& placement, PaneId pane, Direction direction) {
        const auto self = std::find_if(placement.panes.begin(), placement.panes.end(),
                                       [&](const Placed& p) { return p.pane == pane; });
        if (self == placement.panes.end()) return std::nullopt;
        const Rect r = self->rect;

        std::optional<PaneId> best;
        int best_dist = INT_MAX;
        int best_overlap = -1;
        int best_pos = INT_MAX;

        for (const Placed& p : placement.panes) {
            if (p.pane == pane || p.rect.w <= 0 || p.rect.h <= 0) continue;
            const Rect q = p.rect;
            int dist = 0;
            int overlap = 0;
            int pos = 0;
            switch (direction) {
                case Direction::Right:
                    if (q.x < r.x + r.w) continue;
                    dist = q.x - (r.x + r.w);
                    overlap = std::min(r.y + r.h, q.y + q.h) - std::max(r.y, q.y);
                    pos = q.y;
                    break;
                case Direction::Left:
                    if (q.x + q.w > r.x) continue;
                    dist = r.x - (q.x + q.w);
                    overlap = std::min(r.y + r.h, q.y + q.h) - std::max(r.y, q.y);
                    pos = q.y;
                    break;
                case Direction::Down:
                    if (q.y < r.y + r.h) continue;
                    dist = q.y - (r.y + r.h);
                    overlap = std::min(r.x + r.w, q.x + q.w) - std::max(r.x, q.x);
                    pos = q.x;
                    break;
                case Direction::Up:
                    if (q.y + q.h > r.y) continue;
                    dist = r.y - (q.y + q.h);
                    overlap = std::min(r.x + r.w, q.x + q.w) - std::max(r.x, q.x);
                    pos = q.x;
                    break;
            }
            if (overlap <= 0) continue;
            // 近いもの -> 重なりが大きいもの -> 左/上のもの の順に選ぶ。
            const bool better = dist < best_dist ||
                                (dist == best_dist && overlap > best_overlap) ||
                                (dist == best_dist && overlap == best_overlap && pos < best_pos);
            if (better) {
                best = p.pane;
                best_dist = dist;
                best_overlap = overlap;
                best_pos = pos;
            }
        }
        return best;
    }

    std::optional<PaneId> pane_at(const Placement& placement, int x, int y) {
        for (const Placed& p : placement.panes) {
            const Rect& r = p.rect;
            if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return p.pane;
        }
        return std::nullopt;
    }

    bool has_edge(const Layout& layout, PaneId pane, Direction edge) {
        Path path;
        if (!find_path(layout.root, pane, path)) return false;
        return edge_owner(layout.root, path, edge).has_value();
    }

    std::optional<Layout> move_edge(const Layout& layout,
                                    PaneId pane,
                                    Direction edge,
                                    int cells,
                                    Rect area,
                                    const PlaceOptions& opt) {
        Path path;
        if (!find_path(layout.root, pane, path)) return std::nullopt;
        const auto depth = edge_owner(layout.root, path, edge);
        if (!depth) return std::nullopt;

        const Rect r = rect_at(layout.root, path, *depth, area, opt);
        Layout out = layout;
        Node& owner = node_at(out.root, path, *depth);
        const Division d = divide(owner, r, opt);
        if (d.avail <= 0) return std::nullopt;

        // 右・下の辺を外へ = 境界を右・下へ = 1 つ目の子が広がる。左・上はその逆。
        const int delta = (edge == Direction::Right || edge == Direction::Down) ? cells : -cells;
        int extent = d.extent + delta;
        if (d.lo <= d.hi) extent = std::clamp(extent, d.lo, d.hi);
        else extent = std::clamp(extent, 0, d.avail);
        if (extent <= 0 || extent >= d.avail) return std::nullopt; // 片方が消える比率は持たない

        switch (owner.mode) {
            case SizeMode::Ratio: owner.ratio = static_cast<double>(extent) / d.avail; break;
            case SizeMode::FirstCells: owner.cells = extent; break;
            case SizeMode::SecondCells: owner.cells = d.avail - extent; break;
        }
        return out;
    }

    std::optional<Layout> fix_size(const Layout& layout, PaneId pane, int cells) {
        Path path;
        if (!find_path(layout.root, pane, path) || path.empty() || cells <= 0) return std::nullopt;
        Layout out = layout;
        Node& parent = node_at(out.root, path, path.size() - 1);
        parent.mode = path.back() == 0 ? SizeMode::FirstCells : SizeMode::SecondCells;
        parent.cells = cells;
        return out;
    }

    std::optional<FixedSize> fixed_size(const Layout& layout, PaneId pane) {
        Path path;
        if (!find_path(layout.root, pane, path) || path.empty()) return std::nullopt;
        const Node& parent = node_at(layout.root, path, path.size() - 1);
        const SizeMode mine = path.back() == 0 ? SizeMode::FirstCells : SizeMode::SecondCells;
        if (parent.mode != mine) return std::nullopt;
        return FixedSize{parent.axis, parent.cells};
    }

    std::string to_text(const Layout& layout, const std::function<std::string(PaneId)>& label) {
        std::string out;
        write_node(layout.root, label, out);
        return out;
    }

    std::optional<ParsedLayout> from_text(std::string_view text) {
        ParsedLayout parsed;
        Reader r{text};
        if (!read_node(r, 0, parsed.layout.root, parsed)) return std::nullopt;
        r.skip_space();
        if (r.pos != text.size()) return std::nullopt;
        parsed.layout.next_id = static_cast<PaneId>(parsed.labels.size() + 1);
        return parsed;
    }

} // namespace tiling
