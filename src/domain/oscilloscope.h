#pragma once

#include "domain/audio_format.h"
#include "domain/sample_history.h"
#include "domain/wave_history.h"

#include <cstddef>
#include <vector>

namespace acr {

    // 時間軸(画面の横幅に映す長さ)の段階。[ / ] で切り替える。最長は下の static_assert と揃えること。
    constexpr int SCOPE_TIMEBASES_MS[] = {5, 10, 20, 50, 100};
    constexpr int SCOPE_TIMEBASE_COUNT = static_cast<int>(sizeof(SCOPE_TIMEBASES_MS) / sizeof(SCOPE_TIMEBASES_MS[0]));
    constexpr int SCOPE_DEFAULT_TIMEBASE = 2; // 20ms

    // トリガ位置を探す範囲。20Hz の 1 周期(50ms)あれば、可聴域の周期信号は必ず 1 回は上へ横切る。
    // 区間の長さには比例させない(長い区間で履歴に収まらなくなるだけで、得るものが無い)。
    constexpr std::size_t SCOPE_TRIGGER_SEARCH_FRAMES = static_cast<std::size_t>(SAMPLE_RATE) / 20;

    // 最長の区間 + 探索範囲が履歴に収まること。
    static_assert(static_cast<std::size_t>(SAMPLE_RATE) * 100 / 1000 + SCOPE_TRIGGER_SEARCH_FRAMES
                  <= SAMPLE_HISTORY_FRAMES, "SampleHistory is too short for the longest scope timebase");

    // 表示に使う区間の始まり。triggered が false なら、立ち上がりが見つからず直近を素のまま出している。
    struct ScopeTrigger {
        std::size_t start = 0;
        bool triggered = false;
    };

    // モノラルミックスが負から 0 以上へ立ち上がる位置のうち、window_frames を取っても
    // 末尾に収まる最も新しいものを探す。周期信号なら毎回同じ位相から描けるので、絵が流れない。
    // 0 付近のノイズで細かく横切るのを拾わないよう、直前に -(ピーク × 1 割)を下回っていることを条件にする。
    // 無音や短すぎる入力では triggered = false で直近の window_frames を返す。
    ScopeTrigger find_scope_trigger(const std::vector<StereoFrame>& frames, std::size_t window_frames);

    // frames からトリガ位置を決め、window_frames 分を bucket_count 個のバケットに畳んで out へ書く。
    // バケットは波形表示と同じ形なので、描画は render_braille_waveform をそのまま使える。
    // out は表示フレームごとに使い回す(確保を避ける)。
    ScopeTrigger make_scope_buckets(const std::vector<StereoFrame>& frames,
                                    std::size_t window_frames,
                                    std::size_t bucket_count,
                                    std::vector<WaveBucket>& out);

} // namespace acr
