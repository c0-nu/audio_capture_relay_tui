#include "domain/lissajous.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

using namespace acr;

namespace {

    std::vector<StereoFrame> stereo_sine(float amp_l, float amp_r, double phase_r = 0.0) {
        std::vector<StereoFrame> v(LISSAJOUS_FRAMES);
        for (std::size_t i = 0; i < v.size(); ++i) {
            const double t = 2.0 * std::numbers::pi * static_cast<double>(i) / 96.0;
            v[i] = {amp_l * static_cast<float>(std::sin(t)), amp_r * static_cast<float>(std::sin(t + phase_r))};
        }
        return v;
    }

    // 描いた結果の点のある (列, 行) を集める。
    struct Dot { int col; int row; };
    std::vector<Dot> lit_cells(const BrailleBuffer& b, int cols) {
        std::vector<Dot> dots;
        for (std::size_t i = 0; i < b.cells.size(); ++i) {
            if (b.cells[i]) dots.push_back({static_cast<int>(i) % cols, static_cast<int>(i) / cols});
        }
        return dots;
    }

} // namespace

TEST_CASE("リサージュの軸の取り方", "[lissajous]") {
    const StereoFrame mono{0.5f, 0.5f};
    const StereoFrame anti{0.5f, -0.5f};

    auto p = lissajous_point(mono, LissajousMode::LeftRight);
    CHECK(p.x == 0.5f);
    CHECK(p.y == 0.5f);

    // mid/side ではモノラルは縦軸上、逆相は横軸上
    p = lissajous_point(mono, LissajousMode::MidSide);
    CHECK(p.x == Catch::Approx(0.0f));
    CHECK(p.y == Catch::Approx(0.5f));
    p = lissajous_point(anti, LissajousMode::MidSide);
    CHECK(p.x == Catch::Approx(-0.5f));
    CHECK(p.y == Catch::Approx(0.0f));

    // 左だけの音は左上、右だけの音は右上へ傾く(ゴニオメーターの向き)
    p = lissajous_point({0.5f, 0.0f}, LissajousMode::MidSide);
    CHECK(p.x < 0.0f);
    CHECK(p.y > 0.0f);
    p = lissajous_point({0.0f, 0.5f}, LissajousMode::MidSide);
    CHECK(p.x > 0.0f);
    CHECK(p.y > 0.0f);

    // フルスケールでも ±1 に収まる
    p = lissajous_point({1.0f, 1.0f}, LissajousMode::MidSide);
    CHECK(p.y == Catch::Approx(1.0f));
}

TEST_CASE("lissajous_peak は写した座標の最大", "[lissajous]") {
    const auto mono = stereo_sine(0.5f, 0.5f);
    CHECK(lissajous_peak(mono, LissajousMode::LeftRight) == Catch::Approx(0.5f).margin(1e-3));
    CHECK(lissajous_peak(mono, LissajousMode::MidSide) == Catch::Approx(0.5f).margin(1e-3));
    CHECK(lissajous_peak({}, LissajousMode::LeftRight) == 0.0f);
}

TEST_CASE("モノラルは LeftRight で右上がりの対角線、MidSide で中央の縦線", "[lissajous]") {
    constexpr int cols = 20;
    constexpr int rows = 10; // 正方形は 40 x 40 ドット = 20 列 x 10 行
    const auto mono = stereo_sine(0.9f, 0.9f);
    BrailleBuffer buf;

    render_braille_lissajous(mono, cols, rows, LissajousMode::LeftRight, 1.0f, buf);
    REQUIRE(buf.lines.size() == rows);
    for (const auto& d : lit_cells(buf, cols)) {
        // 右上がり: 列が右ほど行が上。正方形なので 2 列で 1 行進む
        CHECK(std::abs((cols - 1 - d.col) / 2 - d.row) <= 1);
    }

    render_braille_lissajous(mono, cols, rows, LissajousMode::MidSide, 1.0f, buf);
    for (const auto& d : lit_cells(buf, cols)) {
        CHECK((d.col == cols / 2 - 1 || d.col == cols / 2));
    }
}

TEST_CASE("リサージュは正方形の領域を中央に取る", "[lissajous]") {
    // 横長の端末: 60 列 x 10 行 -> 正方形は 40 x 40 ドット = 20 列ぶん、左右に 20 列ずつ余白
    const auto wide = stereo_sine(1.0f, 1.0f, std::numbers::pi / 2); // 円
    BrailleBuffer buf;
    render_braille_lissajous(wide, 60, 10, LissajousMode::LeftRight, 1.0f, buf);
    const auto dots = lit_cells(buf, 60);
    REQUIRE_FALSE(dots.empty());
    for (const auto& d : dots) {
        CHECK(d.col >= 20);
        CHECK(d.col < 40);
    }
}

TEST_CASE("リサージュの gain ははみ出した点を端に寄せる", "[lissajous]") {
    const auto big = stereo_sine(0.5f, 0.5f, std::numbers::pi / 2);
    BrailleBuffer buf;
    render_braille_lissajous(big, 20, 10, LissajousMode::LeftRight, 8.0f, buf);
    // 4 倍以上はみ出すので、点はほぼ外周に集まる
    for (const auto& d : lit_cells(buf, 20)) {
        const bool edge = d.col == 0 || d.col == 19 || d.row == 0 || d.row == 9;
        CHECK(edge);
    }
}

TEST_CASE("リサージュは空の入力や 0 サイズでも落ちない", "[lissajous]") {
    BrailleBuffer buf;
    render_braille_lissajous({}, 20, 10, LissajousMode::LeftRight, 1.0f, buf);
    CHECK(buf.lines.size() == 10);
    render_braille_lissajous(stereo_sine(0.5f, 0.5f), 0, 0, LissajousMode::LeftRight, 1.0f, buf);
    CHECK(buf.lines.empty());
}
