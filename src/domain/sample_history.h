#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace acr {

    // 1 フレーム分の L / R(-1〜+1 を基準にした float。音量を掛けた後なので超えることはある)。
    struct StereoFrame {
        float l = 0.0f;
        float r = 0.0f;
    };

    // ビジュアライザ用に、直近の生のステレオ信号を短く溜めておく。
    // WaveHistory(数秒分を min/max に畳んだもの)とは別に持つ。オシロ・リサージュ・
    // スペクトラムはどれも畳む前の信号が要るので、こちらを読む。
    // capture スレッドが書き、表示スレッドが読む。ロックは内部に持つ。
    class SampleHistory {
    public:
        explicit SampleHistory(std::size_t capacity_frames) : frames_(capacity_frames) {}

        // interleaved(S16LE ステレオ)の先頭 frames フレームを gain 倍して積む。
        // capture のホットパスで呼ぶので確保はしない(容量は構築時に取ってある)。
        void append(const std::vector<std::int16_t>& interleaved, std::size_t frames, float gain);

        // 直近 max_frames フレーム(溜まっていなければあるだけ)を古い順に out へ書く。
        // out の容量を使い回せるよう、呼び出し側のバッファへ書く形にしてある。
        void snapshot(std::vector<StereoFrame>& out, std::size_t max_frames) const;

        std::size_t capacity() const { return frames_.size(); }

    private:
        mutable std::mutex mutex_;
        std::vector<StereoFrame> frames_; // 循環配列
        std::size_t head_ = 0;            // 最古のフレームの位置
        std::size_t size_ = 0;
    };

} // namespace acr
