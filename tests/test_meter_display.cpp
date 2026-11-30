#include "domain/meter_display.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

using namespace acr;

namespace {

    // UTF-8 のコードポイント数(バーの文字はどれも 1 セル幅なので、これがセル数)。
    int codepoints(const std::string& s) {
        int n = 0;
        for (unsigned char c : s) {
            if ((c & 0xC0) != 0x80) ++n;
        }
        return n;
    }

    int count_of(const std::string& s, const std::string& glyph) {
        int n = 0;
        for (std::size_t pos = s.find(glyph); pos != std::string::npos; pos = s.find(glyph, pos + glyph.size())) ++n;
        return n;
    }

    const std::string FULL = "█";
    const std::string SHADE = "▒";
    const std::string DOT = "·";

} // namespace

TEST_CASE("amplitude_to_db", "[meter]") {
    CHECK(amplitude_to_db(1.0f) == Catch::Approx(0.0f));
    CHECK(amplitude_to_db(0.5f) == Catch::Approx(-6.0206f).epsilon(1e-4));
    CHECK(amplitude_to_db(0.001f) == Catch::Approx(-60.0f));
    CHECK(std::isinf(amplitude_to_db(0.0f)));
    CHECK(std::isinf(amplitude_to_db(-0.5f)));
}

TEST_CASE("meter_fraction は -60dBFS〜0dBFS を 0〜1 に写す", "[meter]") {
    CHECK(meter_fraction(1.0f) == Catch::Approx(1.0f));
    CHECK(meter_fraction(0.001f) == Catch::Approx(0.0f).margin(1e-5)); // -60dB
    CHECK(meter_fraction(std::pow(10.0f, -30.0f / 20.0f)) == Catch::Approx(0.5f)); // -30dB
    CHECK(meter_fraction(0.0f) == 0.0f);
    CHECK(meter_fraction(0.00001f) == 0.0f); // 下限より小さい
    CHECK(meter_fraction(2.0f) == 1.0f);     // 上限を超えても 1
}

TEST_CASE("level_bar はちょうど width セル", "[meter]") {
    for (int w : {1, 8, 33, 64}) {
        CHECK(codepoints(level_bar(0.0f, 0.0f, w)) == w);
        CHECK(codepoints(level_bar(0.1f, 0.5f, w)) == w);
        CHECK(codepoints(level_bar(1.0f, 1.0f, w)) == w);
    }
    CHECK(level_bar(0.5f, 0.5f, 0).empty());
}

TEST_CASE("level_bar は rms を塗り、rms〜peak を薄く塗る", "[meter]") {
    const float minus30 = std::pow(10.0f, -30.0f / 20.0f);
    const std::string bar = level_bar(minus30, 1.0f, 10); // rms 半分、peak 端まで
    CHECK(count_of(bar, FULL) == 5);
    CHECK(count_of(bar, SHADE) == 5);
    CHECK(count_of(bar, DOT) == 0);

    const std::string silent = level_bar(0.0f, 0.0f, 10);
    CHECK(count_of(silent, DOT) == 10);
}

TEST_CASE("level_bar は peak < rms でも崩れない", "[meter]") {
    // 別々に読んだ atomic なので一瞬逆転し得る。
    const std::string bar = level_bar(1.0f, 0.001f, 10);
    CHECK(count_of(bar, FULL) == 10);
    CHECK(count_of(bar, SHADE) == 0);
}

TEST_CASE("format_db は空白を含まない", "[meter]") {
    CHECK(format_db(1.0f) == "0.0dB");
    CHECK(format_db(0.5f) == "-6.0dB");
    CHECK(format_db(0.0f) == "-inf");
    CHECK(format_db(1e-9f) == "-99.9dB"); // 桁が溢れないよう -99.9 で止める
    CHECK(format_db(0.25f).find(' ') == std::string::npos);
}

TEST_CASE("level_zone", "[meter]") {
    CHECK(level_zone(0.0f) == LevelZone::Normal);
    CHECK(level_zone(0.25f) == LevelZone::Normal); // -12dB
    CHECK(level_zone(0.6f) == LevelZone::Hot);     // 約 -4.4dB
    CHECK(level_zone(0.95f) == LevelZone::Clip);   // 約 -0.4dB
    CHECK(level_zone(1.0f) == LevelZone::Clip);
}
