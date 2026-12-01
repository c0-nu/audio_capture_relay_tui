#include "domain/pan_scope.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using namespace acr;

namespace {

    // 等パワーのパンポットで pos(-1〜+1)に置いた正弦波。
    std::vector<StereoFrame> panned_sine(float pos, float amp = 0.5f) {
        const double theta = (static_cast<double>(pos) + 1.0) * std::numbers::pi / 4.0;
        std::vector<StereoFrame> v(PAN_SCOPE_FRAMES);
        for (std::size_t i = 0; i < v.size(); ++i) {
            const double s = amp * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 96.0);
            v[i] = {static_cast<float>(s * std::cos(theta)), static_cast<float>(s * std::sin(theta))};
        }
        return v;
    }

    // 点のあるセルの列の範囲。
    struct Span { int min_col; int max_col; int count; };
    Span lit_columns(const BrailleBuffer& b, int cols) {
        Span s{cols, -1, 0};
        for (std::size_t i = 0; i < b.cells.size(); ++i) {
            if (!b.cells[i]) continue;
            const int c = static_cast<int>(i) % cols;
            s.min_col = std::min(s.min_col, c);
            s.max_col = std::max(s.max_col, c);
            ++s.count;
        }
        return s;
    }

} // namespace

TEST_CASE("定位は左端 -1、中央 0、右端 +1", "[pan]") {
    CHECK(*pan_position({0.5f, 0.0f}) == Catch::Approx(-1.0f));
    CHECK(*pan_position({0.0f, 0.5f}) == Catch::Approx(1.0f));
    CHECK(*pan_position({0.5f, 0.5f}) == Catch::Approx(0.0f).margin(1e-6));
    // 符号ではなく大きさの比で決まる(波形が負の半周でも同じ位置)
    CHECK(*pan_position({-0.5f, -0.5f}) == Catch::Approx(0.0f).margin(1e-6));
    CHECK(*pan_position({-0.5f, 0.0f}) == Catch::Approx(-1.0f));
}

TEST_CASE("等パワーのパンポットの位置がそのまま出る", "[pan]") {
    for (float pos : {-0.75f, -0.5f, -0.2f, 0.3f, 0.6f}) {
        for (const StereoFrame& f : panned_sine(pos)) {
            if (auto x = pan_position(f)) CHECK(*x == Catch::Approx(pos).margin(1e-4));
        }
    }
}

TEST_CASE("音量を変えても定位の位置は変わらない", "[pan]") {
    const StereoFrame loud{0.8f, 0.4f};
    const StereoFrame quiet{0.08f, 0.04f};
    CHECK(*pan_position(loud) == Catch::Approx(*pan_position(quiet)));
}

TEST_CASE("無音は定位が決まらないので打たない", "[pan]") {
    CHECK_FALSE(pan_position({0.0f, 0.0f}).has_value());
    CHECK_FALSE(pan_point({PAN_SILENCE * 0.5f, 0.0f}).has_value());
    CHECK(pan_point({PAN_SILENCE * 2.0f, 0.0f}).has_value());
}

TEST_CASE("縦はモノラル (L+R)/2", "[pan]") {
    const auto p = pan_point({0.6f, 0.2f});
    REQUIRE(p);
    CHECK(p->y == Catch::Approx(0.4f));
    CHECK(pan_peak(panned_sine(0.0f, 0.5f)) == Catch::Approx(0.5f * std::cos(std::numbers::pi / 4.0)).margin(1e-3));
    CHECK(pan_peak({}) == 0.0f);
}

TEST_CASE("左に置いた音は左、右なら右、モノラルは中央の縦線", "[pan]") {
    const int cols = 41;
    const int rows = 10;
    BrailleBuffer buf;

    render_braille_pan(panned_sine(0.0f), cols, rows, 1.0f, buf);
    Span s = lit_columns(buf, cols);
    CHECK(s.min_col == 20);
    CHECK(s.max_col == 20);

    render_braille_pan(panned_sine(-1.0f), cols, rows, 1.0f, buf);
    s = lit_columns(buf, cols);
    CHECK(s.max_col == 0);

    render_braille_pan(panned_sine(1.0f), cols, rows, 1.0f, buf);
    s = lit_columns(buf, cols);
    CHECK(s.min_col == cols - 1);

    render_braille_pan(panned_sine(-0.5f), cols, rows, 1.0f, buf);
    s = lit_columns(buf, cols);
    CHECK(s.max_col < 20);
    CHECK(s.min_col > 0);
}

TEST_CASE("定位スコープは領域いっぱいに描き、gain は縦にだけ効く", "[pan]") {
    const int cols = 60;
    const int rows = 10;
    BrailleBuffer small;
    BrailleBuffer big;
    render_braille_pan(panned_sine(0.5f, 0.05f), cols, rows, 1.0f, small);
    render_braille_pan(panned_sine(0.5f, 0.05f), cols, rows, 8.0f, big);
    // 横の位置は同じ
    CHECK(lit_columns(small, cols).max_col == lit_columns(big, cols).max_col);
    // 縦に広がった分、点のあるセルが増える
    CHECK(lit_columns(big, cols).count > lit_columns(small, cols).count);
}

TEST_CASE("その回の最大の 1 割未満の点は打たない", "[pan]") {
    // 中央の大きな音のゼロクロス付近に、左に寄った小さな点が混じる
    std::vector<StereoFrame> v = panned_sine(0.0f, 0.5f);
    for (std::size_t i = 0; i < v.size(); i += 7) v[i] = {0.02f, 0.0f};
    const int cols = 41;
    BrailleBuffer buf;
    render_braille_pan(v, cols, 10, 1.0f, buf);
    const Span s = lit_columns(buf, cols);
    CHECK(s.min_col == 20);
    CHECK(s.max_col == 20);

    // 全体が小さくても、同じ割合なら打つ(絶対値ではなく、その回の最大に対する割合)
    render_braille_pan(panned_sine(-1.0f, 0.001f), cols, 10, 1.0f, buf);
    CHECK(lit_columns(buf, cols).count > 0);
}

TEST_CASE("定位スコープは空の入力や 0 サイズでも落ちない", "[pan]") {
    BrailleBuffer buf;
    render_braille_pan({}, 20, 10, 1.0f, buf);
    CHECK(lit_columns(buf, 20).count == 0);
    render_braille_pan(panned_sine(0.0f), 0, 0, 1.0f, buf);
    render_braille_pan(panned_sine(0.0f), 1, 1, 64.0f, buf);
}

TEST_CASE("目盛りは左端 L、中央 C、右端 R", "[pan]") {
    const std::string a = pan_axis(41);
    REQUIRE(a.size() == 41);
    CHECK(a.front() == 'L');
    CHECK(a[20] == 'C');
    CHECK(a.back() == 'R');
    CHECK(pan_axis(0).empty());
    CHECK(pan_axis(1) == "C");
}
