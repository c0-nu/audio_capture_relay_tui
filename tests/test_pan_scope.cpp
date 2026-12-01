#include "domain/pan_scope.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "domain/text_util.h"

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
    CHECK_FALSE(pan_point({PAN_SILENCE * 0.5f, 0.0f}, PanMode::Position).has_value());
    CHECK(pan_point({PAN_SILENCE * 2.0f, 0.0f}, PanMode::Position).has_value());
}

TEST_CASE("縦はモノラル (L+R)/2", "[pan]") {
    const auto p = pan_point({0.6f, 0.2f}, PanMode::Position);
    REQUIRE(p);
    CHECK(p->y == Catch::Approx(0.4f));
    CHECK(pan_peak(panned_sine(0.0f, 0.5f), PanMode::Position) == Catch::Approx(0.5f * std::cos(std::numbers::pi / 4.0)).margin(1e-3));
    CHECK(pan_peak({}, PanMode::Position) == 0.0f);
}

TEST_CASE("左に置いた音は左、右なら右、モノラルは中央の縦線", "[pan]") {
    const int cols = 41;
    const int rows = 10;
    BrailleBuffer buf;

    render_braille_pan(panned_sine(0.0f), cols, rows, PanMode::Position, 1.0f, buf);
    Span s = lit_columns(buf, cols);
    CHECK(s.min_col == 20);
    CHECK(s.max_col == 20);

    render_braille_pan(panned_sine(-1.0f), cols, rows, PanMode::Position, 1.0f, buf);
    s = lit_columns(buf, cols);
    CHECK(s.max_col == 0);

    render_braille_pan(panned_sine(1.0f), cols, rows, PanMode::Position, 1.0f, buf);
    s = lit_columns(buf, cols);
    CHECK(s.min_col == cols - 1);

    render_braille_pan(panned_sine(-0.5f), cols, rows, PanMode::Position, 1.0f, buf);
    s = lit_columns(buf, cols);
    CHECK(s.max_col < 20);
    CHECK(s.min_col > 0);
}

TEST_CASE("定位スコープは領域いっぱいに描き、gain は縦にだけ効く", "[pan]") {
    const int cols = 60;
    const int rows = 10;
    BrailleBuffer small;
    BrailleBuffer big;
    render_braille_pan(panned_sine(0.5f, 0.05f), cols, rows, PanMode::Position, 1.0f, small);
    render_braille_pan(panned_sine(0.5f, 0.05f), cols, rows, PanMode::Position, 8.0f, big);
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
    render_braille_pan(v, cols, 10, PanMode::Position, 1.0f, buf);
    const Span s = lit_columns(buf, cols);
    CHECK(s.min_col == 20);
    CHECK(s.max_col == 20);

    // 全体が小さくても、同じ割合なら打つ(絶対値ではなく、その回の最大に対する割合)
    render_braille_pan(panned_sine(-1.0f, 0.001f), cols, 10, PanMode::Position, 1.0f, buf);
    CHECK(lit_columns(buf, cols).count > 0);
}

TEST_CASE("定位スコープは空の入力や 0 サイズでも落ちない", "[pan]") {
    BrailleBuffer buf;
    render_braille_pan({}, 20, 10, PanMode::Position, 1.0f, buf);
    CHECK(lit_columns(buf, 20).count == 0);
    render_braille_pan(panned_sine(0.0f), 0, 0, PanMode::Position, 1.0f, buf);
    render_braille_pan(panned_sine(0.0f), 1, 1, PanMode::Position, 64.0f, buf);
}

TEST_CASE("目盛りは左端 L、中央 C、右端 R", "[pan]") {
    const std::string a = pan_axis(41, PanMode::Position);
    REQUIRE(a.size() == 41);
    CHECK(a.front() == 'L');
    CHECK(a[20] == 'C');
    CHECK(a.back() == 'R');
    CHECK(pan_axis(0, PanMode::Position).empty());
    CHECK(pan_axis(1, PanMode::Position) == "C");
}

TEST_CASE("符号込みの定位: 同相は Position と同じ、逆相は L / R の外側", "[pan]") {
    CHECK(*phase_position({0.5f, 0.0f}) == Catch::Approx(-1.0f));
    CHECK(*phase_position({-0.5f, 0.0f}) == Catch::Approx(-1.0f));
    CHECK(*phase_position({0.0f, 0.5f}) == Catch::Approx(1.0f));
    CHECK(*phase_position({0.0f, -0.5f}) == Catch::Approx(1.0f));
    CHECK(*phase_position({0.5f, 0.5f}) == Catch::Approx(0.0f).margin(1e-6));
    CHECK(*phase_position({-0.5f, -0.5f}) == Catch::Approx(0.0f).margin(1e-6));
    for (const StereoFrame& f : panned_sine(-0.4f)) {
        if (auto u = phase_position(f)) CHECK(*u == Catch::Approx(*pan_position(f)).margin(1e-4));
    }
    // 完全な逆相は端(±2)。どちらの符号でも同じ状態
    CHECK(std::abs(*phase_position({0.5f, -0.5f})) == Catch::Approx(2.0f));
    CHECK(std::abs(*phase_position({-0.5f, 0.5f})) == Catch::Approx(2.0f));
    // L が主で R が少し逆相なら L の少し外(左)、R が主なら R の少し外(右)
    const float l_side = *phase_position({1.0f, -0.2f});
    CHECK(l_side < -1.0f);
    CHECK(l_side > -2.0f);
    const float r_side = *phase_position({-0.2f, 1.0f});
    CHECK(r_side > 1.0f);
    CHECK(r_side < 2.0f);
    CHECK_FALSE(phase_position({0.0f, 0.0f}).has_value());
}

TEST_CASE("逆相の領域は両端の PAN_PHASE_ZONE に収まる", "[pan]") {
    const float inner = 1.0f - 2.0f * PAN_PHASE_ZONE;
    CHECK(phase_screen_x(0.0f) == 0.0f);
    CHECK(phase_screen_x(1.0f) == Catch::Approx(inner));
    CHECK(phase_screen_x(-1.0f) == Catch::Approx(-inner));
    CHECK(phase_screen_x(2.0f) == Catch::Approx(1.0f));
    CHECK(phase_screen_x(-2.0f) == Catch::Approx(-1.0f));
    CHECK(phase_screen_x(0.5f) == Catch::Approx(0.5f * inner));
    CHECK(phase_screen_x(1.5f) == Catch::Approx(inner + PAN_PHASE_ZONE));
}

TEST_CASE("Phase の縦は符号付きの振幅。モノラルではモノラルの値、逆相でも潰れない", "[pan]") {
    auto p = pan_point({0.4f, 0.4f}, PanMode::Phase);
    REQUIRE(p);
    CHECK(p->y == Catch::Approx(0.4f));
    p = pan_point({-0.4f, -0.4f}, PanMode::Phase);
    REQUIRE(p);
    CHECK(p->y == Catch::Approx(-0.4f));
    p = pan_point({0.4f, -0.4f}, PanMode::Phase);
    REQUIRE(p);
    CHECK(std::abs(p->y) == Catch::Approx(0.4f));
    CHECK(std::abs(p->x) == Catch::Approx(1.0f));
    // フルスケールでも ±1 に収まる
    p = pan_point({1.0f, -1.0f}, PanMode::Phase);
    REQUIRE(p);
    CHECK(std::abs(p->y) <= 1.0f + 1e-6f);
}

TEST_CASE("Phase では逆相の音が両端に縦線として出る", "[pan]") {
    std::vector<StereoFrame> anti = panned_sine(0.0f);
    for (StereoFrame& f : anti) f.r = -f.r;
    const int cols = 41;
    BrailleBuffer buf;
    render_braille_pan(anti, cols, 10, PanMode::Phase, 1.0f, buf);
    // 端の 2 列以外には点が無い(完全な逆相は境目なので、角度の畳み方で右端に出る)
    for (std::size_t i = 0; i < buf.cells.size(); ++i) {
        if (!buf.cells[i]) continue;
        const int c = static_cast<int>(i) % cols;
        CHECK((c == 0 || c == cols - 1));
    }
    CHECK(lit_columns(buf, cols).count >= 3);

    // 同じ音を Position で描くと(潰れて)中央付近にしか出ない
    render_braille_pan(anti, cols, 10, PanMode::Position, 1.0f, buf);
    const Span s = lit_columns(buf, cols);
    CHECK(s.min_col == 20);
    CHECK(s.max_col == 20);
}

TEST_CASE("Phase の目盛りは両端に inv、内側に L / C / R", "[pan]") {
    const std::string a = pan_axis(60, PanMode::Phase);
    REQUIRE(a.size() == 60);
    CHECK(a.substr(0, 3) == "inv");
    CHECK(a.substr(57) == "inv");
    CHECK(a.find('L') != std::string::npos);
    CHECK(a.find('L') > 3);
    CHECK(a.find('C') > a.find('L'));
    CHECK(a.find('R') > a.find('C'));
    CHECK(a.find('R') < 56);
    // 狭くても重ならない(C を優先して、置けないものは省く)
    for (int cols = 1; cols <= 12; ++cols) {
        const std::string n = pan_axis(cols, PanMode::Phase);
        CHECK(static_cast<int>(n.size()) == cols);
        CHECK(n.find('C') != std::string::npos);
    }
}

TEST_CASE("位相相関: モノラル +1、逆相 -1、無相関 0 付近、片側だけ 0、無音は無し", "[pan][correlation]") {
    CHECK(*stereo_correlation(panned_sine(0.0f)) == Catch::Approx(1.0f).margin(1e-4));
    // 片寄せても同相なら +1
    CHECK(*stereo_correlation(panned_sine(-0.5f)) == Catch::Approx(1.0f).margin(1e-4));
    std::vector<StereoFrame> anti = panned_sine(0.0f);
    for (StereoFrame& f : anti) f.r = -f.r;
    CHECK(*stereo_correlation(anti) == Catch::Approx(-1.0f).margin(1e-4));
    // sin と cos(90° ずれ)はほぼ無相関
    std::vector<StereoFrame> quad(PAN_CORRELATION_FRAMES);
    for (std::size_t i = 0; i < quad.size(); ++i) {
        const double t = 2.0 * std::numbers::pi * static_cast<double>(i) / 96.0;
        quad[i] = {0.5f * static_cast<float>(std::sin(t)), 0.5f * static_cast<float>(std::cos(t))};
    }
    CHECK(*stereo_correlation(quad) == Catch::Approx(0.0f).margin(0.01));
    CHECK(*stereo_correlation(panned_sine(-1.0f)) == Catch::Approx(0.0f).margin(1e-3));
    CHECK_FALSE(stereo_correlation(std::vector<StereoFrame>(100)).has_value());
    CHECK_FALSE(stereo_correlation({}).has_value());
}

TEST_CASE("相関のバーは中央から値の位置までを塗る", "[pan][correlation]") {
    const int cols = 40;
    const std::string plus = correlation_bar(1.0f, cols);
    CHECK(display_width(plus) == cols);
    CHECK(plus.rfind("corr +1.00 ", 0) == 0);
    // +1 は右半分が塗られ、┤ の直前まで
    CHECK(plus.find("█┤") != std::string::npos);
    CHECK(plus.find("├█") == std::string::npos);

    const std::string minus = correlation_bar(-1.0f, cols);
    CHECK(display_width(minus) == cols);
    CHECK(minus.find("├█") != std::string::npos);
    CHECK(minus.find("█┤") == std::string::npos);

    const std::string zero = correlation_bar(0.0f, cols);
    CHECK(zero.find("█") == std::string::npos);
    CHECK(zero.find("┼") != std::string::npos);

    const std::string none = correlation_bar(std::nullopt, cols);
    CHECK(display_width(none) == cols);
    CHECK(none.find("--") != std::string::npos);
    CHECK(none.find("█") == std::string::npos);

    CHECK(correlation_bar(0.5f, 0).empty());
    CHECK(display_width(correlation_bar(0.5f, 8)) <= 8);
}
