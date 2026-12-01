#pragma once

// タイル型レイアウトの核。画面(矩形)を枠(ペイン)に分割する二分木と、それへの操作。
//
// このディレクトリは音声にも描画ライブラリにも依存しない(標準ライブラリだけ)。
// いずれ別リポジトリへ切り出す前提なので、acr の型を持ち込まないこと。
//
// 枠の中身はここでは扱わない。木が持つのは PaneId だけで、何を描くかは使う側が
// PaneId -> 中身 の対応で持つ。保存形式(to_text / from_text)も中身はラベル文字列として
// 預かるだけ。
//
// 操作はすべて値を受けて新しい値を返す(元の Layout は変えない)。失敗したら nullopt。
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tiling {

    using PaneId = std::uint32_t;

    // 分割の向き。Row は子を左右に並べる(間に縦の境界線)、Column は上下に積む。
    enum class Axis { Row, Column };

    enum class Direction { Left, Right, Up, Down };

    struct Rect {
        int x = 0;
        int y = 0;
        int w = 0;
        int h = 0;
    };

    // 節の大きさの決め方。
    //   Ratio       … 1 つ目の子が ratio の割合(境界線の分を除いた長さに対して)
    //   FirstCells  … 1 つ目の子が cells セル固定、残りは 2 つ目
    //   SecondCells … 2 つ目の子が cells セル固定
    // 固定は「端末が大きくなっても大きくならないでほしい枠」(メーター等)のため。
    // 辺を動かしても方式は変わらない(固定なら固定のまま cells が変わる)。
    enum class SizeMode { Ratio, FirstCells, SecondCells };

    // 葉なら children が空で pane が有効。節なら children がちょうど 2 つ。
    struct Node {
        PaneId pane = 0;
        Axis axis = Axis::Row;
        SizeMode mode = SizeMode::Ratio;
        double ratio = 0.5;
        int cells = 0;
        std::vector<Node> children;

        bool is_leaf() const { return children.empty(); }
    };

    struct Layout {
        Node root;
        PaneId next_id = 2; // 次に作る枠の番号。番号は使い回さない
    };

    // 枠 1 つ(PaneId 1)だけのレイアウト。
    Layout make_layout();

    // 左上から順(木の深さ優先)の枠の一覧。
    std::vector<PaneId> panes(const Layout& layout);
    bool contains(const Layout& layout, PaneId pane);

    struct SplitResult {
        Layout layout;
        PaneId created = 0;
    };

    // target を 2 つに割り、side の側に新しい枠を作る。元の枠は反対側に残る。
    std::optional<SplitResult> split(const Layout& layout, PaneId target, Direction side);

    // レイアウト全体の side の側に新しい枠を作る(例: 画面の一番下に横長の枠)。
    SplitResult split_root(const Layout& layout, Direction side);

    // 枠を消し、兄弟がその場所を引き継ぐ。最後の 1 つは消せない。
    std::optional<Layout> close(const Layout& layout, PaneId pane);

    // 2 つの枠の位置を入れ替える(大きさは場所に付いたまま)。
    std::optional<Layout> swap(const Layout& layout, PaneId a, PaneId b);

    // 矩形の割り当て方。
    struct PlaceOptions {
        int column_gap = 1; // Row の子の間に空ける列数(縦の境界線を描く場所)
        int row_gap = 0;    // Column の子の間に空ける行数
        int min_width = 1;  // 1 枠の最小の幅
        int min_height = 1; // 1 枠の最小の高さ
    };

    struct Placed {
        PaneId pane = 0;
        Rect rect;
    };

    // 子の間の隙間(gap が 0 なら出ない)。境界線を描く場所。
    struct Separator {
        Axis axis = Axis::Row; // Row なら縦の線(x 固定、y から length 行)、Column なら横の線
        int x = 0;
        int y = 0;
        int length = 0;
    };

    struct Placement {
        std::vector<Placed> panes;
        std::vector<Separator> separators;
    };

    // 各枠の矩形。最小の大きさは子孫まで見て守る(入れ子の奥の枠が潰れないように)。
    // area がそもそも足りないときは、守れる分だけ守って残りは 0 幅/0 高さになりうる。
    Placement place(const Layout& layout, Rect area, const PlaceOptions& opt = {});

    // 画面上で pane の direction 側にある枠。木の形ではなく位置で決める
    // (木の形で決めると、見た目の隣と食い違うことがある)。
    std::optional<PaneId> neighbor(const Placement& placement, PaneId pane, Direction direction);

    // 点 (x, y) を含む枠。境界線の上や領域の外なら nullopt。
    std::optional<PaneId> pane_at(const Placement& placement, int x, int y);

    // pane の edge の辺が、他の枠との境界になっているか(画面の端なら false)。
    bool has_edge(const Layout& layout, PaneId pane, Direction edge);

    // pane の edge の辺を cells だけ外へ動かす(負なら内へ)。動かせる限界で止まる。
    // 割合として持つので、端末の大きさが変わっても比率は保たれる。
    std::optional<Layout> move_edge(const Layout& layout,
                                    PaneId pane,
                                    Direction edge,
                                    int cells,
                                    Rect area,
                                    const PlaceOptions& opt = {});

    // pane とその兄弟の節(pane の親)の大きさを、pane の側を cells セル固定にする。
    // 既定のレイアウトを組むとき用。pane が根なら nullopt。
    std::optional<Layout> fix_size(const Layout& layout, PaneId pane, int cells);

    // pane の側がセル数固定なら、その向き(親の Axis)とセル数。割合の枠や根なら nullopt。
    struct FixedSize {
        Axis axis = Axis::Row;
        int cells = 0;
    };
    std::optional<FixedSize> fixed_size(const Layout& layout, PaneId pane);

    // 保存形式。例: (col 3 meters (row 0.5 scope spectrum))
    // 大きさは 小数 = 割合、正の整数 = 1 つ目の子のセル数、負の整数 = 2 つ目の子のセル数。
    // 葉は label が返す文字列(空白と括弧を含まないこと)。PaneId は保存しない。
    std::string to_text(const Layout& layout, const std::function<std::string(PaneId)>& label);

    struct ParsedLayout {
        Layout layout;
        std::vector<std::pair<PaneId, std::string>> labels; // 枠ごとのラベル(panes() と同じ順)
    };

    std::optional<ParsedLayout> from_text(std::string_view text);

} // namespace tiling
