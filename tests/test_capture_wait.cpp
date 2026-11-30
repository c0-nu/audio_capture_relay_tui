#include "domain/capture_wait.h"

#include <catch2/catch_test_macros.hpp>

using namespace acr;

namespace {

    constexpr int CHUNK = 960; // 20ms

} // namespace

TEST_CASE("サーバ側に余裕があれば、残り 1 チャンクになるまで待てる", "[capture_wait]") {
    // 70ms 残っている -> 50ms 分待ってよい。
    CHECK(capture_wait_budget_frames(3360, CHUNK) == 3360 - CHUNK);
}

TEST_CASE("サーバ側が空に近くても半チャンクは待つ", "[capture_wait]") {
    // すでに途切れている(または途切れかけている)ので、待って失うものは小さい。
    // ここで埋めると、その分がレイテンシとして残り後で drop の連打になる。
    CHECK(capture_wait_budget_frames(0, CHUNK) == CHUNK / 2);
    CHECK(capture_wait_budget_frames(CHUNK, CHUNK) == CHUNK / 2);
    CHECK(capture_wait_budget_frames(CHUNK + 100, CHUNK) == CHUNK / 2);
}

TEST_CASE("待ち時間はサーバ側の残りに対して単調", "[capture_wait]") {
    std::int64_t prev = capture_wait_budget_frames(0, CHUNK);
    for (std::int64_t out = 0; out <= 10 * CHUNK; out += 37) {
        const auto b = capture_wait_budget_frames(out, CHUNK);
        CHECK(b >= prev);
        CHECK(b < out + CHUNK); // 残りより長くは待たない(最低待ちの分を除く)
        prev = b;
    }
}
