#include "domain/pane_set.h"

#include <catch2/catch_test_macros.hpp>

using namespace acr;

namespace {

    tiling::Rect rect_of(const PaneSet& set, tiling::PaneId id, tiling::Rect area) {
        for (const auto& p : tiling::place(set.layout, area, pane_place_options()).panes)
            if (p.pane == id) return p.rect;
        FAIL("pane not placed");
        return {};
    }

    PaneKind kind_at(const PaneSet& set, std::size_t index) {
        return set.settings.at(tiling::panes(set.layout).at(index)).kind;
    }

} // namespace

TEST_CASE("既定のレイアウトは 上にメーター(行数固定)、下にビジュアライザ", "[panes]") {
    PaneDefaults d;
    d.relay = true;
    d.view = ViewKind::Spectrum;
    const PaneSet set = default_panes(d);
    REQUIRE(tiling::panes(set.layout).size() == 2);
    CHECK(kind_at(set, 0) == PaneKind::Meters);
    CHECK(kind_at(set, 1) == PaneKind::Spectrum);

    const auto meters = *find_pane(set, PaneKind::Meters);
    CHECK(rect_of(set, meters, {0, 1, 80, 22}).h == meters_pane_rows(true));
    CHECK(rect_of(set, meters, {0, 1, 80, 60}).h == meters_pane_rows(true)); // 端末が高くても同じ
}

TEST_CASE("中継しないときはメーターの枠が 1 行低い", "[panes]") {
    CHECK(meters_pane_rows(false) == meters_pane_rows(true) - 1);
    PaneDefaults d;
    d.relay = false;
    const PaneSet set = default_panes(d);
    CHECK(rect_of(set, *find_pane(set, PaneKind::Meters), {0, 0, 80, 22}).h == meters_pane_rows(false));
}

TEST_CASE("view が none ならメーターだけ", "[panes]") {
    PaneDefaults d;
    d.view = ViewKind::Hidden;
    const PaneSet set = default_panes(d);
    REQUIRE(tiling::panes(set.layout).size() == 1);
    CHECK(kind_at(set, 0) == PaneKind::Meters);
}

TEST_CASE("詳細は最下段に、行数固定で入る", "[panes]") {
    PaneDefaults d;
    d.details = true;
    const PaneSet set = default_panes(d);
    REQUIRE(tiling::panes(set.layout).size() == 3);
    CHECK(kind_at(set, 2) == PaneKind::Details);
    const tiling::Rect r = rect_of(set, *find_pane(set, PaneKind::Details), {0, 1, 80, 22});
    CHECK(r.h == details_pane_rows(true));
    CHECK(r.y + r.h == 23);
    CHECK(r.w == 80);
}

TEST_CASE("d は詳細の枠を出し入れする", "[panes]") {
    const PaneSet base = default_panes({});
    const PaneSet opened = toggle_details(base, true);
    CHECK(find_pane(opened, PaneKind::Details).has_value());
    const PaneSet closed = toggle_details(opened, true);
    CHECK_FALSE(find_pane(closed, PaneKind::Details).has_value());
    CHECK(tiling::panes(closed.layout).size() == 2);
    CHECK(closed.settings.size() == 2);
}

TEST_CASE("詳細しか無い画面で d を押しても空にはならない", "[panes]") {
    PaneSet only;
    only.layout = tiling::make_layout();
    only.settings[1].kind = PaneKind::Details;
    const PaneSet after = toggle_details(only, true);
    REQUIRE(tiling::panes(after.layout).size() == 1);
    CHECK(kind_at(after, 0) == PaneKind::Meters);
}

TEST_CASE("レイアウトモードで作った枠は波形、閉じた枠の設定は消える", "[panes]") {
    const PaneSet base = default_panes({});
    tiling::EditorState st;
    st.focus = 2;
    auto add = tiling::edit(base.layout, st, tiling::EditInput::Add, {0, 0, 80, 20});
    add = tiling::edit(add.layout, add.state, tiling::EditInput::Right, {0, 0, 80, 20});
    REQUIRE(add.created);
    const PaneSet added = apply_edit(base, add, WaveformStyle::Line);
    CHECK(added.settings.at(*add.created).kind == PaneKind::Waveform);
    CHECK(added.settings.at(*add.created).style == WaveformStyle::Line);

    const auto close = tiling::edit(added.layout, add.state, tiling::EditInput::Close, {0, 0, 80, 20});
    REQUIRE(close.closed);
    const PaneSet removed = apply_edit(added, close, WaveformStyle::Line);
    CHECK(removed.settings.count(*close.closed) == 0);
    CHECK(removed.settings.size() == tiling::panes(removed.layout).size());
}

TEST_CASE("保存形式は中身の種類ごと往復する", "[panes]") {
    PaneDefaults d;
    d.view = ViewKind::Lissajous;
    d.details = true;
    const PaneSet set = default_panes(d);
    const std::string text = panes_to_text(set);
    CHECK(text == "(col -5 (col 4 meters lissajous) details)");

    const auto back = panes_from_text(text, WaveformStyle::Envelope);
    REQUIRE(back);
    CHECK(panes_to_text(*back) == text);
    CHECK(kind_at(*back, 1) == PaneKind::Lissajous);
}

TEST_CASE("知らない中身が入った保存形式は読まない", "[panes]") {
    CHECK_FALSE(panes_from_text("(row 0.5 meters spectrogram)", WaveformStyle::Envelope).has_value());
    CHECK_FALSE(panes_from_text("(row 0.5 meters", WaveformStyle::Envelope).has_value());
    CHECK(panes_from_text("scope", WaveformStyle::Envelope).has_value());
}

TEST_CASE("種類の巡回", "[panes]") {
    CHECK(next_visualizer(PaneKind::Lissajous) == PaneKind::Pan);
    CHECK(next_visualizer(PaneKind::Pan) == PaneKind::Spectrum);
    CHECK(next_visualizer(PaneKind::Spectrum) == PaneKind::Waveform);
    CHECK(next_visualizer(PaneKind::Meters) == PaneKind::Meters);
    PaneKind k = PaneKind::Meters;
    for (int i = 0; i < 7; ++i) k = next_pane_kind(k);
    CHECK(k == PaneKind::Meters);
    for (PaneKind p : {PaneKind::Meters, PaneKind::Details, PaneKind::Waveform, PaneKind::Scope,
                       PaneKind::Lissajous, PaneKind::Pan, PaneKind::Spectrum}) {
        CHECK(parse_pane_kind(pane_kind_name(p)) == p);
    }
    CHECK_FALSE(pane_kind_of(ViewKind::Hidden).has_value());
}

TEST_CASE("起動時は保存済みのレイアウトを使い、読めなければ既定にして知らせる", "[panes]") {
    PaneDefaults d;
    const std::optional<std::string> saved = std::string("(row 0.5 scope spectrum)");

    auto used = initial_panes(saved, d, true);
    CHECK_FALSE(used.saved_unreadable);
    CHECK(panes_to_text(used.panes) == "(row 0.5000 scope spectrum)");

    auto ignored = initial_panes(saved, d, false); // --view を明示したとき
    CHECK(panes_to_text(ignored.panes) == panes_to_text(default_panes(d)));

    auto none = initial_panes(std::nullopt, d, true);
    CHECK_FALSE(none.saved_unreadable);
    CHECK(panes_to_text(none.panes) == panes_to_text(default_panes(d)));

    auto broken = initial_panes(std::string("(row 0.5 scope"), d, true);
    CHECK(broken.saved_unreadable);
    CHECK(panes_to_text(broken.panes) == panes_to_text(default_panes(d)));

    d.details = true;
    auto with_details = initial_panes(saved, d, true);
    CHECK(find_pane(with_details.panes, PaneKind::Details).has_value());
}

TEST_CASE("別のモードで保存したメーターと詳細の高さは、このモードの行数に合わせる", "[panes]") {
    const auto load = [](const char* text, bool relay) {
        PaneDefaults d;
        d.relay = relay;
        return panes_to_text(initial_panes(std::string(text), d, true).panes);
    };
    // 中継ありで保存 → --no-relay で開く(空行が残っていた)
    CHECK(load("(col 4 meters waveform)", false) == "(col 3 meters waveform)");
    // 逆向き(レイテンシの行が隠れていた)
    CHECK(load("(col 3 meters waveform)", true) == "(col 4 meters waveform)");
    // 詳細は下側の固定(負の数)。メーターと一緒に直る
    CHECK(load("(col -5 (col 4 meters waveform) details)", false) == "(col -3 (col 3 meters waveform) details)");
    CHECK(load("(col -3 (col 3 meters waveform) details)", true) == "(col -5 (col 4 meters waveform) details)");
}

TEST_CASE("利用者が動かした高さと、左右に並べた枠の幅はそのまま", "[panes]") {
    const auto load = [](const char* text, bool relay) {
        PaneDefaults d;
        d.relay = relay;
        return panes_to_text(initial_panes(std::string(text), d, true).panes);
    };
    CHECK(load("(col 6 meters waveform)", false) == "(col 6 meters waveform)");
    CHECK(load("(col 4 meters waveform)", true) == "(col 4 meters waveform)");   // 同じモード
    CHECK(load("(row 4 meters waveform)", false) == "(row 4 meters waveform)");   // 幅の固定
    CHECK(load("(col 0.5000 meters waveform)", false) == "(col 0.5000 meters waveform)");
    CHECK(load("(col 4 waveform meters)", false) == "(col 4 waveform meters)");   // 固定はメーターの側ではない
}
