#pragma once

#include <cstdint>

// リングが 1 チャンク分に満たないとき、すぐ埋める(= 音を作る)のではなく、
// capture が届くのをどれだけ待ってよいか。
//
// 負荷でプロセスが一瞬止まると、明けた直後は playback がサーバ側キューを
// 補充しようとして先に走り、capture の backlog(サーバ側に溜まっていて数 ms で
// 届く)より先にリングを読み切ることがある。そこで埋めると:
//   - 埋め草(保持 -> フェード)そのものが「ブツッ」と鳴る
//   - 埋めた分だけ合計レイテンシが増え、ドリフト補正がそれを払うために
//     数秒間クロスフェードの drop を連打する(実測: 35ms の停止 1 回で
//     underruns 15 回 / 3370f、続く 5 秒で drop 1000 回)。これが「負荷中だけ
//     ガビガビする」の正体だった
// サーバ側にまだ音が残っているなら、待っても耳に届く音は途切れない。
// 待つほうが正しい。
//
// 待ってよいのは「サーバ側の残り - 1 チャンク」まで(書いた分が届く前に
// サーバ側が空にならない範囲)。すでに空に近い場合も、最低半チャンクは待つ。
// その時点でもう途切れているので、待って失うものは小さい。逆に埋めると、
// 上のとおりレイテンシとして残る。
namespace acr {

    constexpr std::int64_t capture_wait_budget_frames(std::int64_t downstream_frames, int chunk_frames) {
        const std::int64_t min_wait = chunk_frames / 2;
        const std::int64_t room = downstream_frames - chunk_frames;
        return room > min_wait ? room : min_wait;
    }

} // namespace acr
