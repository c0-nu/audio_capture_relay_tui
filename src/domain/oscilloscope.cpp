#include "domain/oscilloscope.h"

#include <algorithm>
#include <cmath>

namespace acr {

    namespace {

        float mono_of(const StereoFrame& f) {
            return std::clamp((f.l + f.r) * 0.5f, -1.0f, 1.0f);
        }

        // 無音とみなすピーク(約 -80dBFS)。これ未満ではトリガを探さない。
        constexpr float SILENCE_PEAK = 1e-4f;

        // 0 付近の細かい揺れで再トリガしないための幅(ピークに対する割合)。
        constexpr float HYSTERESIS_RATIO = 0.1f;

    } // namespace

    ScopeTrigger find_scope_trigger(const std::vector<StereoFrame>& frames, std::size_t window_frames) {
        const std::size_t n = frames.size();
        ScopeTrigger free_run;
        free_run.start = n > window_frames ? n - window_frames : 0;
        if (n <= window_frames) return free_run;

        const std::size_t latest = n - window_frames; // ここより後から始めると区間が末尾からはみ出す
        const std::size_t begin = latest > SCOPE_TRIGGER_SEARCH_FRAMES ? latest - SCOPE_TRIGGER_SEARCH_FRAMES : 0;

        float peak = 0.0f;
        for (std::size_t i = begin; i < n; ++i) peak = std::max(peak, std::abs(mono_of(frames[i])));
        if (peak < SILENCE_PEAK) return free_run;
        const float hysteresis = peak * HYSTERESIS_RATIO;

        // 前から順に見て、条件を満たす最後の立ち上がりを取る。
        bool armed = false;
        ScopeTrigger found;
        float prev = mono_of(frames[begin]);
        for (std::size_t i = begin + 1; i <= latest; ++i) {
            const float v = mono_of(frames[i]);
            if (prev < -hysteresis) armed = true;
            if (armed && prev < 0.0f && v >= 0.0f) {
                found.start = i;
                found.triggered = true;
                armed = false;
            }
            prev = v;
        }
        return found.triggered ? found : free_run;
    }

    ScopeTrigger make_scope_buckets(const std::vector<StereoFrame>& frames,
                                    std::size_t window_frames,
                                    std::size_t bucket_count,
                                    std::vector<WaveBucket>& out) {
        const ScopeTrigger trig = find_scope_trigger(frames, window_frames);
        const std::size_t avail = std::min(window_frames, frames.size() - trig.start);
        const std::size_t buckets = std::min(bucket_count, avail);
        out.resize(buckets);

        for (std::size_t b = 0; b < buckets; ++b) {
            const std::size_t from = trig.start + b * avail / buckets;
            const std::size_t to = std::max(from + 1, trig.start + (b + 1) * avail / buckets);
            WaveBucket bucket;
            bucket.min = bucket.max = mono_of(frames[from]);
            for (std::size_t i = from; i < to; ++i) {
                const float v = mono_of(frames[i]);
                bucket.min = std::min(bucket.min, v);
                bucket.max = std::max(bucket.max, v);
                bucket.last = v;
            }
            out[b] = bucket;
        }
        return trig;
    }

} // namespace acr
