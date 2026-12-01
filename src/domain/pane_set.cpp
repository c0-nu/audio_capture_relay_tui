#include "domain/pane_set.h"

namespace acr {

    namespace {

        PaneSettings settings_for(PaneKind kind, WaveformStyle style) {
            PaneSettings s;
            s.kind = kind;
            s.style = style;
            return s;
        }

        // 中継の有無で行数が変わる枠の、もう片方のモードでの行数(なければ 0)と、このモードでの行数。
        struct RowsByMode {
            int other = 0;
            int mine = 0;
        };

        RowsByMode rows_by_mode(PaneKind kind, bool relay) {
            if (kind == PaneKind::Meters) return {meters_pane_rows(!relay), meters_pane_rows(relay)};
            if (kind == PaneKind::Details) return {details_pane_rows(!relay), details_pane_rows(relay)};
            return {};
        }

    } // namespace

    int meters_pane_rows(bool relay) { return PANE_TITLE_ROWS + 2 + (relay ? 1 : 0); }

    int details_line_count(bool relay) { return relay ? 4 : 2; }

    int details_pane_rows(bool relay) { return PANE_TITLE_ROWS + details_line_count(relay); }

    tiling::PlaceOptions pane_place_options() {
        tiling::PlaceOptions opt;
        opt.column_gap = 1;  // 左右に並んだ枠の間に縦線
        opt.row_gap = 0;     // 上下は各枠の見出しが区切りになる
        opt.min_width = 10;
        opt.min_height = PANE_TITLE_ROWS + 1;
        return opt;
    }

    PaneSet default_panes(const PaneDefaults& d) {
        PaneSet set;
        set.layout = tiling::make_layout();
        const tiling::PaneId meters = set.layout.root.pane;
        set.settings[meters] = settings_for(PaneKind::Meters, d.style);

        if (auto kind = pane_kind_of(d.view)) {
            auto s = tiling::split(set.layout, meters, tiling::Direction::Down);
            auto fixed = tiling::fix_size(s->layout, meters, meters_pane_rows(d.relay));
            set.layout = std::move(*fixed);
            set.settings[s->created] = settings_for(*kind, d.style);
        }
        if (d.details) set = toggle_details(set, d.relay);
        return set;
    }

    std::optional<tiling::PaneId> find_pane(const PaneSet& set, PaneKind kind) {
        for (tiling::PaneId id : tiling::panes(set.layout)) {
            const auto it = set.settings.find(id);
            if (it != set.settings.end() && it->second.kind == kind) return id;
        }
        return std::nullopt;
    }

    PaneSet toggle_details(const PaneSet& set, bool relay) {
        PaneSet out = set;
        if (auto id = find_pane(set, PaneKind::Details)) {
            if (auto closed = tiling::close(set.layout, *id)) {
                out.layout = std::move(*closed);
                out.settings.erase(*id);
            } else {
                // 詳細しか無い画面では閉じずに、メーターへ替える(空の画面にしない)。
                out.settings[*id].kind = PaneKind::Meters;
            }
            return out;
        }
        auto s = tiling::split_root(set.layout, tiling::Direction::Down);
        auto fixed = tiling::fix_size(s.layout, s.created, details_pane_rows(relay));
        out.layout = std::move(*fixed);
        out.settings[s.created] = settings_for(PaneKind::Details, WaveformStyle::Envelope);
        return out;
    }

    PaneSet apply_edit(const PaneSet& set, const tiling::EditResult& result, WaveformStyle style) {
        PaneSet out;
        out.layout = result.layout;
        out.settings = set.settings;
        if (result.closed) out.settings.erase(*result.closed);
        if (result.created) out.settings[*result.created] = settings_for(PaneKind::Waveform, style);
        return out;
    }

    std::string panes_to_text(const PaneSet& set) {
        return tiling::to_text(set.layout, [&](tiling::PaneId id) {
            const auto it = set.settings.find(id);
            return std::string(pane_kind_name(it != set.settings.end() ? it->second.kind : PaneKind::Waveform));
        });
    }

    std::optional<PaneSet> panes_from_text(std::string_view text, WaveformStyle style) {
        auto parsed = tiling::from_text(text);
        if (!parsed) return std::nullopt;
        PaneSet set;
        set.layout = std::move(parsed->layout);
        for (const auto& [id, label] : parsed->labels) {
            auto kind = parse_pane_kind(label);
            if (!kind) return std::nullopt;
            set.settings[id] = settings_for(*kind, style);
        }
        return set;
    }

    PaneSet adapt_fixed_rows(const PaneSet& set, bool relay) {
        PaneSet out = set;
        for (const auto& [id, settings] : set.settings) {
            const RowsByMode rows = rows_by_mode(settings.kind, relay);
            if (rows.other == rows.mine) continue;
            const auto fixed = tiling::fixed_size(out.layout, id);
            if (!fixed || fixed->axis != tiling::Axis::Column || fixed->cells != rows.other) continue;
            if (auto resized = tiling::fix_size(out.layout, id, rows.mine)) out.layout = std::move(*resized);
        }
        return out;
    }

    InitialPanes initial_panes(const std::optional<std::string>& saved, const PaneDefaults& d, bool use_saved) {
        InitialPanes out;
        if (use_saved && saved) {
            if (auto parsed = panes_from_text(*saved, d.style)) {
                out.panes = adapt_fixed_rows(*parsed, d.relay);
                if (d.details && !find_pane(out.panes, PaneKind::Details)) {
                    out.panes = toggle_details(out.panes, d.relay);
                }
                return out;
            }
            out.saved_unreadable = true;
        }
        out.panes = default_panes(d);
        return out;
    }

} // namespace acr
