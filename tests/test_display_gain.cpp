#include "domain/display_gain.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace acr;

TEST_CASE("{ / } は ×1 〜 ×16 の上に auto を置いて上下する", "[gain]") {
    int level = DISPLAY_GAIN_DEFAULT;
    CHECK(display_gain_fixed(level) == 1.0f);
    CHECK(display_gain_down(level) == level); // 下端で止まる

    level = display_gain_up(level);
    CHECK(display_gain_fixed(level) == 2.0f);
    for (int i = 0; i < 10; ++i) level = display_gain_up(level);
    CHECK(display_gain_is_auto(level));       // 上端は auto
    CHECK(display_gain_up(level) == level);
    CHECK(display_gain_fixed(display_gain_down(level)) == 16.0f);
}

TEST_CASE("wave_peak は min / max の絶対値の最大", "[gain]") {
    CHECK(wave_peak({}) == 0.0f);
    CHECK(wave_peak({{-0.5f, 0.2f, 0.0f}, {-0.1f, 0.3f, 0.1f}}) == 0.5f);
}

TEST_CASE("auto は入った瞬間に目標へ飛び、ピークが上がれば即座に下げる", "[gain]") {
    // ピーク 0.1 -> 0.8 / 0.1 = 8 倍
    float g = auto_gain_step(0.0f, 0.1f, 0.05f);
    CHECK(g == Catch::Approx(8.0f));

    g = auto_gain_step(g, 0.4f, 0.05f);
    CHECK(g == Catch::Approx(2.0f));
}

TEST_CASE("auto はピークが下がってもゆっくりしか上げない", "[gain]") {
    float g = auto_gain_step(0.0f, 0.4f, 0.05f); // 2 倍
    g = auto_gain_step(g, 0.05f, 0.5f);          // 目標 16 倍、0.5 秒では √2 倍まで
    CHECK(g == Catch::Approx(2.0f * 1.41421f).epsilon(1e-3));

    for (int i = 0; i < 100; ++i) g = auto_gain_step(g, 0.05f, 0.05f);
    CHECK(g == Catch::Approx(16.0f)); // 十分経てば目標に着き、越えない
}

TEST_CASE("auto は 1 倍〜上限に収まり、無音では据え置く", "[gain]") {
    CHECK(auto_gain_step(0.0f, 1.0f, 0.05f) == 1.0f);            // 大きい音でも縮小はしない
    CHECK(auto_gain_step(0.0f, 0.002f, 0.05f) == AUTO_GAIN_MAX); // 小さい音は上限まで
    CHECK(auto_gain_step(5.0f, 0.0f, 0.05f) == 5.0f);            // 無音は据え置き
    CHECK(auto_gain_step(0.0f, 0.0f, 0.05f) == 1.0f);            // 決まる前に無音なら 1 倍
}

TEST_CASE("display_gain_label", "[gain]") {
    CHECK(display_gain_label(0, 1.0f) == "x1");
    CHECK(display_gain_label(3, 8.0f) == "x8");
    CHECK(display_gain_label(DISPLAY_GAIN_AUTO, 12.4f) == "auto x12");
}
