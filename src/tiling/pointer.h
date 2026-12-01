#pragma once

// マウス(ポインタ)での操作。クリックで枠を選び、境界をつかんでドラッグで動かす。
//
// editor.h と同じく、受け取るのは抽象的な入力(押した・動いた・離した と座標)だけ。
// 端末からのイベントの読み方と描画は使う側。
//
// つかめる場所(境界の取っ手):
//   左右の境界 … column_gap の列(gap が 0 なら右側の枠の 1 列目)
//   上下の境界 … row_gap の行(gap が 0 なら下側の枠の 1 行目。見出しを置く使い方を想定)
// 取っ手は右側・下側の枠の Left / Up の辺として返す。
//
// ドラッグは「つかんだ時点のレイアウト」から毎回計算し直す。動かした差分を積み上げると、
// 限界で止まった分とポインタの位置がずれていく(戻したときに境界が付いてこない)。
#include "tiling/layout.h"

#include <optional>

namespace tiling {

    struct EdgeHit {
        PaneId pane = 0;
        Direction edge = Direction::Left;
    };

    // (x, y) にある境界の取っ手。無ければ nullopt。
    std::optional<EdgeHit> edge_at(const Placement& placement, Rect area, int x, int y, const PlaceOptions& opt = {});

    enum class PointerAction { Press, Motion, Release };

    struct PointerState {
        bool pressed = false;
        bool moved = false;          // 押した位置から動いたか(動いていなければ離したときにクリック)
        int x = 0;                   // 押した位置
        int y = 0;
        std::optional<EdgeHit> edge; // つかんでいる境界
        Layout origin;               // つかんだ時点のレイアウト
    };

    struct PointerResult {
        Layout layout;
        PointerState state;
        std::optional<PaneId> clicked; // 動かさずに離した。押した位置の枠
    };

    PointerResult pointer(const Layout& layout,
                          const PointerState& state,
                          PointerAction action,
                          int x,
                          int y,
                          Rect area,
                          const PlaceOptions& opt = {});

    // ドラッグ中か(つかんだ境界を強調して描くため)。
    inline bool dragging(const PointerState& s) { return s.pressed && s.edge.has_value(); }

} // namespace tiling
