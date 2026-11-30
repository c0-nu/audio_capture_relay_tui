#include "domain/sample_history.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <vector>

using namespace acr;

namespace {

    // L = i、R = -i のフレームを n 個(i は start から)。
    std::vector<std::int16_t> ramp(int start, int n) {
        std::vector<std::int16_t> v;
        for (int i = 0; i < n; ++i) {
            v.push_back(static_cast<std::int16_t>(start + i));
            v.push_back(static_cast<std::int16_t>(-(start + i)));
        }
        return v;
    }

    float as_float(int sample) { return sample / 32768.0f; }

} // namespace

TEST_CASE("SampleHistory は溜まった分だけを古い順に返す", "[samples]") {
    SampleHistory h(8);
    std::vector<StereoFrame> out;

    h.snapshot(out, 8);
    CHECK(out.empty());

    h.append(ramp(1, 3), 3, 1.0f);
    h.snapshot(out, 8);
    REQUIRE(out.size() == 3);
    CHECK(out[0].l == Catch::Approx(as_float(1)));
    CHECK(out[2].l == Catch::Approx(as_float(3)));
    CHECK(out[2].r == Catch::Approx(as_float(-3)));
}

TEST_CASE("SampleHistory は容量を超えたら古いものから捨てる", "[samples]") {
    SampleHistory h(4);
    std::vector<StereoFrame> out;
    h.append(ramp(1, 3), 3, 1.0f);
    h.append(ramp(4, 3), 3, 1.0f); // 1..6 のうち 3..6 が残る
    h.snapshot(out, 100);
    REQUIRE(out.size() == 4);
    CHECK(out[0].l == Catch::Approx(as_float(3)));
    CHECK(out[3].l == Catch::Approx(as_float(6)));
}

TEST_CASE("SampleHistory::snapshot は直近 max_frames だけを返す", "[samples]") {
    SampleHistory h(8);
    std::vector<StereoFrame> out;
    h.append(ramp(1, 6), 6, 1.0f);
    h.snapshot(out, 2);
    REQUIRE(out.size() == 2);
    CHECK(out[0].l == Catch::Approx(as_float(5)));
    CHECK(out[1].l == Catch::Approx(as_float(6)));
}

TEST_CASE("SampleHistory は gain を掛けて積み、frames より先は読まない", "[samples]") {
    SampleHistory h(8);
    std::vector<StereoFrame> out;
    h.append(ramp(100, 4), 2, 0.5f); // 4 フレーム渡して 2 フレームだけ使う
    h.snapshot(out, 8);
    REQUIRE(out.size() == 2);
    CHECK(out[1].l == Catch::Approx(as_float(101) * 0.5f));

    // バッファより大きい frames を渡しても、はみ出して読まない
    h.append(ramp(1, 1), 10, 1.0f);
    h.snapshot(out, 8);
    CHECK(out.size() == 3);
}
