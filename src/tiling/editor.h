#pragma once

// レイアウトを手で組み替える操作(レイアウトモード)の状態機械。
//
// キーの割り当ては使う側が決める。ここが受け取るのは抽象的な入力(EditInput)だけで、
// 返すのは新しいレイアウトと状態。描画もしない(どの辺を選んでいるか等は状態から読む)。
//
// 流れ:
//   Select     … 矢印で枠を選ぶ。Add / Close / Move / Resize で各モードへ。Confirm / Cancel で終わる
//   ChooseSide … 矢印の向きに新しい枠を作る(作った枠が選択中になる)
//   Move       … 矢印の向きの隣と入れ替える(何度でも)。Confirm / Cancel で Select へ
//   ChooseEdge … 矢印で動かす辺を選ぶ(境界になっている辺だけ)。Confirm で MoveEdge へ
//   MoveEdge   … 矢印でその辺を 1 セルずつ動かす。Confirm / Cancel で Select へ
//
// 辺を先に選ばせるのは、真ん中の枠で「→」が広げるのか狭めるのか曖昧になるのを避けるため。
#include "tiling/layout.h"

#include <optional>
#include <vector>

namespace tiling {

    enum class EditInput { Left, Right, Up, Down, Confirm, Cancel, Add, Close, Move, Resize };

    enum class EditMode { Select, ChooseSide, Move, ChooseEdge, MoveEdge };

    struct EditorState {
        EditMode mode = EditMode::Select;
        PaneId focus = 1;
        Direction edge = Direction::Right;      // ChooseEdge / MoveEdge で選んでいる辺
        Direction last_edge = Direction::Right; // 次に ChooseEdge へ入ったときの初期値
    };

    struct EditResult {
        Layout layout;
        EditorState state;
        bool finished = false;          // Select で Confirm / Cancel。レイアウトモードを抜ける
        std::optional<PaneId> created;  // 新しく作った枠(中身を決めるのは使う側)
        std::optional<PaneId> closed;   // 閉じた枠(中身を捨てるのは使う側)
    };

    EditResult edit(const Layout& layout,
                    const EditorState& state,
                    EditInput input,
                    Rect area,
                    const PlaceOptions& opt = {});

    // いま効く入力。キー一覧を出すため(使う側がキーの名前に置き換えて並べる)。
    std::vector<EditInput> available_inputs(const Layout& layout, const EditorState& state);

    // 閉じた枠の代わりに選ぶ枠。閉じる前の矩形の左上を、閉じた後に受け持つ枠。
    PaneId focus_after_close(const Placement& after, Rect closed_rect, PaneId fallback);

} // namespace tiling
