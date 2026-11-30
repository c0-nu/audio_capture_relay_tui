#include "domain/spectrum.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <cmath>
#include <numbers>
#include <vector>

using namespace acr;

namespace {

    std::vector<StereoFrame> tone(double hz, float amp, std::size_t n = SPECTRUM_FFT_SIZE) {
        std::vector<StereoFrame> v(n);
        for (std::size_t i = 0; i < n; ++i) {
            const float s = amp * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / SAMPLE_RATE));
            v[i] = {s, s};
        }
        return v;
    }

    std::size_t argmax(const std::vector<float>& v) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < v.size(); ++i) if (v[i] > v[best]) best = i;
        return best;
    }

    const float BIN_HZ = static_cast<float>(SAMPLE_RATE) / static_cast<float>(SPECTRUM_FFT_SIZE);

} // namespace

TEST_CASE("fft_inplace は DC とビン上の正弦波を正しく出す", "[spectrum]") {
    std::vector<std::complex<float>> a(8, {1.0f, 0.0f});
    fft_inplace(a);
    CHECK(std::abs(a[0]) == Catch::Approx(8.0f));
    for (std::size_t k = 1; k < 8; ++k) CHECK(std::abs(a[k]) == Catch::Approx(0.0f).margin(1e-5));

    // cos(2π·2i/16) はビン 2 と 14 にだけ N/2 ずつ
    std::vector<std::complex<float>> b(16);
    for (std::size_t i = 0; i < 16; ++i) b[i] = static_cast<float>(std::cos(2.0 * std::numbers::pi * 2.0 * static_cast<double>(i) / 16.0));
    fft_inplace(b);
    for (std::size_t k = 0; k < 16; ++k) {
        const float expected = (k == 2 || k == 14) ? 8.0f : 0.0f;
        CHECK(std::abs(b[k]) == Catch::Approx(expected).margin(1e-4));
    }
}

TEST_CASE("フルスケールの正弦波は 0dBFS 付近に出る", "[spectrum]") {
    SpectrumAnalyzer an;
    std::vector<float> amps;
    // ビンのちょうど上に乗る周波数(窓の取りこぼしが無い)
    const double hz = 86.0 * BIN_HZ; // 約 1008Hz
    an.analyze(tone(hz, 1.0f), amps);
    REQUIRE(amps.size() == SPECTRUM_FFT_SIZE / 2 + 1);
    CHECK(argmax(amps) == 86);
    CHECK(amps[86] == Catch::Approx(1.0f).epsilon(0.01));

    // -20dB の音は 0.1
    an.analyze(tone(hz, 0.1f), amps);
    CHECK(amps[86] == Catch::Approx(0.1f).epsilon(0.01));
}

TEST_CASE("足りない入力は前を 0 で埋め、空でも落ちない", "[spectrum]") {
    SpectrumAnalyzer an;
    std::vector<float> amps;
    an.analyze({}, amps);
    REQUIRE(amps.size() == SPECTRUM_FFT_SIZE / 2 + 1);
    for (float a : amps) CHECK(a == 0.0f);

    an.analyze(tone(1000.0, 0.5f, 1000), amps);
    CHECK(argmax(amps) == static_cast<std::size_t>(std::lround(1000.0 / BIN_HZ)));
}

TEST_CASE("対数軸は 20Hz が左端、20kHz が右端、1 デケードが等間隔", "[spectrum]") {
    CHECK(spectrum_x_of_hz(20.0f, 301) == Catch::Approx(0.0f).margin(1e-3));
    CHECK(spectrum_x_of_hz(20000.0f, 301) == Catch::Approx(300.0f));
    CHECK(spectrum_x_of_hz(200.0f, 301) == Catch::Approx(100.0f));
    CHECK(spectrum_x_of_hz(2000.0f, 301) == Catch::Approx(200.0f));
}

TEST_CASE("spectrum_columns は音の高さに応じた列に山を作る", "[spectrum]") {
    SpectrumAnalyzer an;
    std::vector<float> amps, cols;
    for (double hz : {60.0, 440.0, 1000.0, 8000.0}) {
        an.analyze(tone(hz, 0.5f), amps);
        spectrum_columns(amps, 200, cols);
        REQUIRE(cols.size() == 200);
        const auto expected = spectrum_x_of_hz(static_cast<float>(hz), 200);
        CHECK(std::abs(static_cast<float>(argmax(cols)) - expected) <= 2.0f);
    }
    // 低域で列がビンの間に落ちても、空の列(0)が並ばない
    an.analyze(tone(60.0, 0.5f), amps);
    spectrum_columns(amps, 200, cols);
    const int c60 = static_cast<int>(spectrum_x_of_hz(60.0f, 200));
    for (int c = c60 - 3; c <= c60 + 3; ++c) CHECK(cols[static_cast<std::size_t>(c)] > 0.01f);
}

TEST_CASE("hold_spectrum は即座に上げ、ゆっくり下げる", "[spectrum]") {
    std::vector<float> held;
    hold_spectrum(held, {1.0f, 0.1f}, 0.05f); // 初回はそのまま
    REQUIRE(held.size() == 2);
    CHECK(held[0] == Catch::Approx(0.0f).margin(1e-4));
    CHECK(held[1] == Catch::Approx(-20.0f));

    hold_spectrum(held, {0.0f, 1.0f}, 0.1f);
    CHECK(held[0] == Catch::Approx(-SPECTRUM_FALL_DB_PER_SEC * 0.1f)); // 3dB だけ落ちる
    CHECK(held[1] == Catch::Approx(0.0f).margin(1e-4));                  // 上がるのは即座

    for (int i = 0; i < 100; ++i) hold_spectrum(held, {0.0f, 0.0f}, 0.1f);
    CHECK(held[0] == SPECTRUM_FLOOR_DB); // 下端で止まる

    hold_spectrum(held, {0.5f, 0.5f, 0.5f}, 0.1f); // 列数が変わったら作り直す
    CHECK(held.size() == 3);
    CHECK(held[2] == Catch::Approx(-6.02f).margin(0.01f));
}

TEST_CASE("render_braille_spectrum は dB に応じた高さで描く", "[spectrum]") {
    BrailleBuffer buf;
    // 0dB は上端まで、下端は空、-45dB はちょうど半分
    const std::vector<float> held = {0.0f, 0.0f, SPECTRUM_FLOOR_DB, SPECTRUM_FLOOR_DB, -45.0f, -45.0f};
    render_braille_spectrum(held, 3, 4, SpectrumStyle::Bars, 1.0f, buf);
    REQUIRE(buf.cells.size() == 12);
    for (int row = 0; row < 4; ++row) {
        CHECK(buf.cells[static_cast<std::size_t>(row * 3 + 0)] == 0xFF);  // 全部塗る
        CHECK(buf.cells[static_cast<std::size_t>(row * 3 + 1)] == 0x00);  // 何も無い
        CHECK(buf.cells[static_cast<std::size_t>(row * 3 + 2)] == (row >= 2 ? 0xFF : 0x00)); // 下半分
    }

    // gain ×2(+6dB)で下端ぎりぎりの値が持ち上がる
    render_braille_spectrum({-88.0f, -88.0f}, 1, 4, SpectrumStyle::Bars, 1.0f, buf);
    CHECK(buf.cells[3] == 0x00);
    render_braille_spectrum({-88.0f, -88.0f}, 1, 4, SpectrumStyle::Bars, 2.0f, buf);
    CHECK(buf.cells[3] != 0x00);

    // 線の描き方は列ごとに 1 点(隣と同じ高さなら縦に伸びない)
    render_braille_spectrum({-45.0f, -45.0f}, 1, 4, SpectrumStyle::Line, 1.0f, buf);
    int dots = 0;
    for (unsigned char c : buf.cells) dots += std::popcount(c);
    CHECK(dots == 2);
}

TEST_CASE("spectrum_axis は幅ちょうどで、ラベルが重ならない", "[spectrum]") {
    for (int cols : {20, 40, 79, 120}) {
        const std::string axis = spectrum_axis(cols);
        CHECK(static_cast<int>(axis.size()) == cols);
    }
    const std::string wide = spectrum_axis(120);
    CHECK(wide.find("100") != std::string::npos);
    CHECK(wide.find("1k") != std::string::npos);
    CHECK(wide.find("10k") != std::string::npos);
    // 1k は対数軸で 20Hz〜20kHz の約 57% の位置
    CHECK(std::abs(static_cast<int>(wide.find("1k")) - static_cast<int>(120 * 0.566)) <= 1);
    CHECK(spectrum_axis(0).empty());
}
