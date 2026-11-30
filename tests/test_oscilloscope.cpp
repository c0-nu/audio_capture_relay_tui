#include "domain/oscilloscope.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using namespace acr;

namespace {

    // 周期 period フレームの正弦波を n フレーム。phase はフレーム単位のずれ。
    std::vector<StereoFrame> sine(std::size_t n, double period, double phase = 0.0, float amp = 0.5f) {
        std::vector<StereoFrame> v(n);
        for (std::size_t i = 0; i < n; ++i) {
            const float s = amp * static_cast<float>(std::sin(2.0 * std::numbers::pi * (static_cast<double>(i) + phase) / period));
            v[i] = {s, s};
        }
        return v;
    }

    float mono(const StereoFrame& f) { return (f.l + f.r) * 0.5f; }

} // namespace

TEST_CASE("オシロのトリガは立ち上がりのゼロクロスに揃う", "[scope]") {
    const auto frames = sine(4000, 100.0, 37.0);
    const auto trig = find_scope_trigger(frames, 960);
    REQUIRE(trig.triggered);
    CHECK(mono(frames[trig.start - 1]) < 0.0f);
    CHECK(mono(frames[trig.start]) >= 0.0f);
    // 区間が末尾に収まり、かつ 1 周期以内で最も新しい
    CHECK(trig.start + 960 <= frames.size());
    CHECK(trig.start + 960 + 100 > frames.size());
}

TEST_CASE("オシロのトリガは位相がずれても同じ位相から描く", "[scope]") {
    // 新しいサンプルが届いて末尾がずれても、描き始めの値はほぼ同じ(絵が流れない)。
    for (double phase : {0.0, 13.0, 50.0, 81.5}) {
        const auto frames = sine(4000, 100.0, phase);
        const auto trig = find_scope_trigger(frames, 960);
        REQUIRE(trig.triggered);
        // 0 以上になった最初のフレームなので、0 から高々 1 フレーム分(振幅 0.5 × 2π / 100 ≈ 0.031)
        CHECK(mono(frames[trig.start]) >= 0.0f);
        CHECK(mono(frames[trig.start]) < 0.032f);
        CHECK(mono(frames[trig.start + 25]) > 0.4f); // 1/4 周期後は山の近く
    }
}

TEST_CASE("無音や短すぎる入力ではトリガせず直近を出す", "[scope]") {
    const std::vector<StereoFrame> silent(4000);
    auto trig = find_scope_trigger(silent, 960);
    CHECK_FALSE(trig.triggered);
    CHECK(trig.start == 4000 - 960);

    const auto short_input = sine(500, 100.0);
    trig = find_scope_trigger(short_input, 960);
    CHECK_FALSE(trig.triggered);
    CHECK(trig.start == 0);

    const std::vector<StereoFrame> empty;
    trig = find_scope_trigger(empty, 960);
    CHECK_FALSE(trig.triggered);
    CHECK(trig.start == 0);
}

TEST_CASE("0 付近の小さな揺れではトリガしない", "[scope]") {
    // 大きな正弦波に、0 付近を細かく行き来するノイズを乗せた区間を混ぜても、
    // 揺れの位置ではなく本来の立ち上がりで揃う。
    auto frames = sine(4000, 400.0);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const float jitter = (i % 2 == 0) ? 0.01f : -0.01f;
        frames[i].l += jitter;
        frames[i].r += jitter;
    }
    const auto trig = find_scope_trigger(frames, 960);
    REQUIRE(trig.triggered);
    // 周期 400 の立ち上がりは 400 の倍数付近
    const auto phase = trig.start % 400;
    CHECK((phase <= 2 || phase >= 398));
}

TEST_CASE("make_scope_buckets は区間を指定数に畳む", "[scope]") {
    const auto frames = sine(4000, 100.0);
    std::vector<WaveBucket> out;
    const auto trig = make_scope_buckets(frames, 960, 160, out);
    REQUIRE(trig.triggered);
    REQUIRE(out.size() == 160);
    for (const auto& b : out) {
        CHECK(b.min <= b.last);
        CHECK(b.last <= b.max);
        CHECK(b.max <= 0.5f + 1e-5f);
    }

    // 区間より多くは作らない(1 バケット 1 フレーム)
    make_scope_buckets(frames, 50, 160, out);
    CHECK(out.size() == 50);

    // 空でも落ちない
    const std::vector<StereoFrame> empty;
    make_scope_buckets(empty, 960, 160, out);
    CHECK(out.empty());
}
