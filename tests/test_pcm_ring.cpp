#include "domain/audio_format.h"
#include "domain/pcm_ring.h"
#include "domain/splice.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <deque>
#include <vector>

using namespace acr;

namespace {

    // frames 個のフレームを作る。値はフレーム番号(+offset)。
    std::vector<int16_t> ramp(std::size_t frames, int offset = 0) {
        std::vector<int16_t> v(frames * CHANNELS);
        for (std::size_t f = 0; f < frames; ++f) {
            v[f * CHANNELS + 0] = static_cast<int16_t>(offset + static_cast<int>(f));
            v[f * CHANNELS + 1] = static_cast<int16_t>(offset + static_cast<int>(f));
        }
        return v;
    }

    // 呼び出し側でバッファを使い回す API を、テストでは値で受け取れるように包む。
    struct Popped {
        std::vector<int16_t> samples;
        bool underrun = false;
        std::size_t frames = 0;
    };

    Popped take(PcmRing& ring, std::size_t frames) {
        Popped p;
        auto r = ring.pop(frames, p.samples);
        p.underrun = r.underrun;
        p.frames = r.frames;
        return p;
    }

    // 循環化前と同じ、連続した deque を使う単純な参照実装。
    // PcmRing の物理的な折り返しや再確保が、論理的な音声列を変えないことを比べる。
    class ReferenceRing {
    public:
        bool push(const std::vector<int16_t>& samples, std::size_t max_frames) {
            samples_.insert(samples_.end(), samples.begin(), samples.end());
            return trim(max_frames) > 0;
        }

        std::size_t trim(std::size_t max_frames) {
            const std::size_t frames_now = frames_buffered();
            if (frames_now <= max_frames) return 0;

            const std::size_t drop_frames = frames_now - max_frames;
            const std::size_t remaining_frames = frames_now - drop_frames;
            const std::size_t fade = std::min<std::size_t>({
                static_cast<std::size_t>(SPLICE_FADE_FRAMES), drop_frames, remaining_frames});

            for (std::size_t i = 0; i < fade; ++i) {
                const float t = splice_gain(i, fade);
                for (int ch = 0; ch < CHANNELS; ++ch) {
                    const std::size_t a = (drop_frames - fade + i) * CHANNELS
                        + static_cast<std::size_t>(ch);
                    const std::size_t b = (drop_frames + i) * CHANNELS
                        + static_cast<std::size_t>(ch);
                    samples_[b] = mix_sample(static_cast<float>(samples_[a]),
                                             static_cast<float>(samples_[b]), t);
                }
            }

            samples_.erase(samples_.begin(),
                           samples_.begin() + static_cast<std::ptrdiff_t>(drop_frames * CHANNELS));
            return drop_frames;
        }

        Popped pop(std::size_t frames) {
            Popped result;
            result.frames = std::min(frames, frames_buffered());
            result.underrun = result.frames < frames;
            const std::size_t samples = result.frames * CHANNELS;
            result.samples.assign(samples_.begin(),
                                  samples_.begin() + static_cast<std::ptrdiff_t>(samples));
            samples_.erase(samples_.begin(),
                           samples_.begin() + static_cast<std::ptrdiff_t>(samples));
            return result;
        }

        std::size_t frames_buffered() const { return samples_.size() / CHANNELS; }

    private:
        std::deque<int16_t> samples_;
    };

} // namespace

TEST_CASE("push した分だけ溜まり、pop した分だけ減る", "[ring]") {
    PcmRing ring;

    auto pushed = ring.push(ramp(100), 10000);
    CHECK_FALSE(pushed.trimmed);
    CHECK(ring.frames_buffered() == 100);

    auto popped = take(ring, 40);
    CHECK_FALSE(popped.underrun);
    CHECK(popped.samples.size() == 40 * CHANNELS);
    CHECK(ring.frames_buffered() == 60);
}

TEST_CASE("pop は先頭から順に返す", "[ring]") {
    PcmRing ring;
    ring.push(ramp(10), 10000);

    auto first = take(ring, 4);
    CHECK(first.samples.front() == 0);
    CHECK(first.samples.back() == 3);

    auto second = take(ring, 4);
    CHECK(second.samples.front() == 4);
}

TEST_CASE("足りなければ取れるだけ返して underrun を立てる", "[ring]") {
    PcmRing ring;
    ring.push(ramp(5), 10000);

    auto popped = take(ring, 20);
    CHECK(popped.underrun);
    CHECK(popped.samples.size() == 5 * CHANNELS);
    CHECK(ring.frames_buffered() == 0);

    auto empty = take(ring, 1);
    CHECK(empty.underrun);
    CHECK(empty.samples.empty());
}

TEST_CASE("空のリングから 0 フレーム要求しても underrun にしない", "[ring]") {
    PcmRing ring;
    auto popped = take(ring, 0);
    CHECK_FALSE(popped.underrun);
    CHECK(popped.samples.empty());
}

TEST_CASE("上限を超えたら古い方を落とす", "[ring]") {
    PcmRing ring;

    ring.push(ramp(100), 1000);
    auto pushed = ring.push(ramp(1000, 1000), 1000);

    CHECK(pushed.trimmed);
    CHECK(ring.frames_buffered() == 1000);

    // 残るのは新しい方。末尾はクロスフェードの影響を受けない。
    auto all = take(ring, 1000);
    CHECK(all.samples.back() == static_cast<int16_t>(1000 + 999));
}

TEST_CASE("trim は単独でも呼べて、落とした数を返す", "[ring]") {
    PcmRing ring;
    ring.push(ramp(500), 100000);

    CHECK(ring.trim(200) == 300);
    CHECK(ring.frames_buffered() == 200);

    CHECK(ring.trim(200) == 0);   // 既に収まっていれば何もしない
    CHECK(ring.trim(999) == 0);
    CHECK(ring.frames_buffered() == 200);
}

TEST_CASE("pop は渡したバッファを使い回す", "[ring]") {
    PcmRing ring;
    ring.push(ramp(10), 10000);

    std::vector<int16_t> buf(999, 42); // 前回の中身が残っている想定
    auto r = ring.pop(4, buf);

    CHECK(r.frames == 4);
    CHECK_FALSE(r.underrun);
    CHECK(buf.size() == 4 * CHANNELS); // 使う分だけに切り詰まる
    CHECK(buf.front() == 0);
    CHECK(buf.back() == 3);
}

TEST_CASE("事前確保した循環バッファの端をまたいでも順序を保つ", "[ring]") {
    PcmRing ring;
    ring.prepare(5, 3);

    ring.push(ramp(5), 5);
    auto first = take(ring, 4);
    REQUIRE(first.frames == 4);
    CHECK(first.samples.front() == 0);
    CHECK(first.samples.back() == 3);

    ring.push(ramp(3, 100), 5);
    auto middle = take(ring, 2);
    REQUIRE(middle.frames == 2);
    CHECK(middle.samples[0] == 4);
    CHECK(middle.samples[2] == 100);

    ring.push(ramp(3, 200), 5); // 論理データが物理バッファの末尾と先頭にまたがる
    auto rest = take(ring, 5);
    REQUIRE(rest.frames == 5);
    CHECK(rest.samples[0] == 101);
    CHECK(rest.samples[2] == 102);
    CHECK(rest.samples[4] == 200);
    CHECK(rest.samples[6] == 201);
    CHECK(rest.samples[8] == 202);
}

TEST_CASE("循環バッファは長時間の折り返しと trim 後も参照実装と一致する", "[ring]") {
    constexpr std::size_t max_frames = 31;
    constexpr std::size_t max_push_frames = 7;

    PcmRing ring;
    ring.prepare(max_frames, max_push_frames);
    ReferenceRing reference;

    // 実行系や標準ライブラリに依存せず、毎回同じ系列になる LCG。
    std::uint32_t random_state = 0x52e3bfb7U;
    auto next_random = [&]() {
        random_state = random_state * 1664525U + 1013904223U;
        return random_state;
    };
    auto make_samples = [&](std::size_t frames) {
        std::vector<int16_t> samples(frames * CHANNELS);
        for (auto& sample : samples) {
            // クロスフェードでも飽和しにくい範囲で、左右を含め各サンプルを異ならせる。
            sample = static_cast<int16_t>(static_cast<int>(next_random() % 60001U) - 30000);
        }
        return samples;
    };

    for (std::size_t step = 0; step < 50000; ++step) {
        CAPTURE(step);
        switch (next_random() % 3U) {
        case 0: {
            const std::size_t frames = next_random() % (max_push_frames + 1);
            auto samples = make_samples(frames);
            const auto actual = ring.push(samples, max_frames);
            const bool expected_trimmed = reference.push(samples, max_frames);
            REQUIRE(actual.trimmed == expected_trimmed);
            break;
        }
        case 1: {
            const std::size_t frames = next_random() % 10U;
            const auto actual = take(ring, frames);
            const auto expected = reference.pop(frames);
            REQUIRE(actual.frames == expected.frames);
            REQUIRE(actual.underrun == expected.underrun);
            REQUIRE(actual.samples == expected.samples);
            break;
        }
        case 2: {
            const std::size_t target = next_random() % (max_frames + 1);
            REQUIRE(ring.trim(target) == reference.trim(target));
            break;
        }
        }
        REQUIRE(ring.frames_buffered() == reference.frames_buffered());
    }

    const auto actual = take(ring, ring.frames_buffered());
    const auto expected = reference.pop(reference.frames_buffered());
    REQUIRE(actual.samples == expected.samples);
}
