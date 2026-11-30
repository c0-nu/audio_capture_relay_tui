#include "domain/sample_history.h"

#include <algorithm>

namespace acr {

    void SampleHistory::append(const std::vector<std::int16_t>& interleaved, std::size_t frames, float gain) {
        frames = std::min(frames, interleaved.size() / 2);
        std::lock_guard<std::mutex> lk(mutex_);
        const std::size_t cap = frames_.size();
        if (cap == 0) return;

        for (std::size_t f = 0; f < frames; ++f) {
            StereoFrame fr;
            fr.l = (interleaved[f * 2 + 0] / 32768.0f) * gain;
            fr.r = (interleaved[f * 2 + 1] / 32768.0f) * gain;
            frames_[(head_ + size_) % cap] = fr;
            if (size_ < cap) ++size_;
            else head_ = (head_ + 1) % cap;
        }
    }

    void SampleHistory::snapshot(std::vector<StereoFrame>& out, std::size_t max_frames) const {
        std::lock_guard<std::mutex> lk(mutex_);
        const std::size_t n = std::min(max_frames, size_);
        out.resize(n);
        if (n == 0) return;
        const std::size_t cap = frames_.size();
        const std::size_t first = head_ + (size_ - n);
        for (std::size_t i = 0; i < n; ++i) out[i] = frames_[(first + i) % cap];
    }

} // namespace acr
