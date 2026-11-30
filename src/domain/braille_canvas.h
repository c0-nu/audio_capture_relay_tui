#pragma once

#include <string>
#include <vector>

namespace acr {

    // Unicode 点字(U+2800〜)のキャンバス。1 セル = 横 2 × 縦 4 ドット。
    // 波形・オシロ・リサージュが共通で使う。表示フレームごとに使い回して確保を避けるため、
    // 不変値を返す通常のドメイン API の例外として in-place で書く。
    struct BrailleBuffer {
        std::vector<unsigned char> cells; // セルごとのドットのビット
        std::vector<std::string> lines;   // 仕上げた結果(UTF-8、行ごと)
    };

    // cols x rows セルの白紙にする(容量は使い回す)。
    void braille_begin(BrailleBuffer& buf, int cols, int rows);

    // ドット座標(x: 0..cols*2-1、y: 0..rows*4-1、y は下向き)に点を打つ。範囲外は無視。
    void braille_plot(BrailleBuffer& buf, int cols, int rows, int x, int y);

    // cells を UTF-8 の行へ書き出す。結果は buf.lines。
    void braille_finish(BrailleBuffer& buf, int cols, int rows);

} // namespace acr
