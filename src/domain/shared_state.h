#pragma once

#include "domain/audio_format.h"
#include "domain/error_log.h"
#include "domain/pcm_ring.h"
#include "domain/sample_history.h"
#include "domain/wave_history.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace acr {

    // スレッド間で共有する可変状態。
    // 所有するのは main(Composition Root)。capture / playback / 表示 の各スレッドは
    // 参照だけを受け取る。読み書きは atomic か、内部にロックを持つ型越し。
    struct SharedState {
        // 実行中フラグ。false になったら全スレッドが自分で抜ける。
        std::atomic<bool> running{true};

        // 続行不能で止めたか。ユーザーが q / Ctrl+C で止めた場合は false のまま。
        std::atomic<bool> aborted{false};

        bool is_running() const { return running.load(); }
        void request_stop() { running.store(false); }

        void abort(const std::string& message) {
            errors.report(message);
            aborted.store(true);
            running.store(false);
        }

        // 波形表示用の履歴(モノラルミックス)。
        WaveHistory wave{WAVE_BUCKET_SAMPLES, WAVE_HISTORY_BUCKETS};

        // ビジュアライザ用の直近の生信号(ステレオ。メーターと同じく音量を掛けた後)。
        SampleHistory samples{SAMPLE_HISTORY_FRAMES};

        // capture(producer)と playback(consumer)の間のリングバッファ。
        PcmRing ring;

        // 生のリング水位は ring.frames_buffered() が正。ここには置かない(二重管理を避ける)。
        std::atomic<std::int64_t> smoothed_total_frames{0};    // 平滑後の合計滞留(表示用)
        std::atomic<std::int64_t> downstream_frames{0};        // サーバ側キューの滞留(表示用)
        std::atomic<std::int64_t> effective_target_frames{0};  // 実際に狙っている水位
        std::atomic<bool> raised_target{false};                // 要求値では届かず押し上げた
        std::atomic<std::int64_t> drift_ms{0};                 // signed: +too much buffered, -starving
        std::atomic<std::uint64_t> underruns{0};               // times playback ran out of buffered audio
        std::atomic<std::uint64_t> underrun_frames{0};         // frames padded because the ring actually ran out
        // 枯れてはいないが、ドリフト補正で 1 チャンク未満しか消費せず埋めた回数。
        // underruns には出ないので、これが無いと「健全に見えるのに音が削れる」状態に気付けない。
        std::atomic<std::uint64_t> pads{0};
        std::atomic<std::uint64_t> pad_frames{0};              // frames intentionally repeated by drift correction
        std::atomic<std::uint64_t> stretches{0};               // intentional under-consume corrections handled by interpolation
        std::atomic<std::uint64_t> stretch_frames{0};           // frames gained by intentional time stretching
        std::atomic<std::uint64_t> drops{0};                   // times drift correction consumed beyond one chunk
        std::atomic<std::uint64_t> drop_frames{0};             // frames intentionally skipped by drift correction
        // リングが足りず、埋める代わりに capture を待った回数(待った末に埋めたら underruns にも出る)。
        std::atomic<std::uint64_t> capture_waits{0};
        std::atomic<std::uint64_t> overflow_trims{0};          // times the ring buffer hit its safety-net cap

        // リアルタイム優先度になったスレッドの数。中継中は 4(capture / playback と、それぞれの
        // libpulse の通信スレッド)、--no-relay では 2。0 なら rtkit に頼めなかった。
        std::atomic<int> realtime_threads{0};

        std::atomic<float> volume{1.0f};
        std::atomic<bool> muted{false};
        // 主表示の種類・描き方・一時停止・詳細の開閉は表示スレッドしか触らないので、
        // ここには置かない(adapters/tui_ncurses の TuiSettings と run_tui の中)。

        std::atomic<float> rms_l{0.0f};
        std::atomic<float> rms_r{0.0f};
        std::atomic<float> peak_l{0.0f};
        std::atomic<float> peak_r{0.0f};
        std::atomic<float> clip_ratio{0.0f};
        std::atomic<std::uint64_t> frames_captured{0};

        // 直近のエラー。出力は表示層に任せる(TUI 中に stderr へ書くと画面が壊れる)。
        ErrorLog errors;

        // 起動時に一度だけ書き、以降は読むだけ。
        // false なら再生ストリームを作らない(取り込んで表示するだけ)。
        // このとき音量・レイテンシ・drift 系のカウンタはどれも意味を持たない。
        bool relay_enabled = true;
        std::string source_name;
        std::string source_description;
        bool source_is_monitor = false;

        // 出力先。空なら PulseAudio の既定 sink に任せる。
        std::string sink_name;
        std::string sink_description;
    };

} // namespace acr
