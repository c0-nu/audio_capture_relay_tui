#pragma once

#include <cstddef>
#include <optional>
#include <string>

// 文字列の小道具。端末の幅に合わせて UTF-8 を壊さずに切り詰める shorten が本体。
namespace acr {

    std::string safe(const char* s);
    std::string lower(std::string s);

    // 端末に出したときのセル数。全角(日本語など)は 2、結合文字は 0、それ以外は 1。
    // バイト数で数えると、日本語のデバイス名が余白を残したまま切れてしまう。
    int display_width(const std::string& s);

    // max_cells セルに収まるよう、UTF-8 の文字境界で切る。
    // 収まらない場合、max_cells > 3 なら末尾に "..." を付ける。
    std::string shorten(const std::string& s, int max_cells);

    // 全桁が数字のときだけ true。負号・空白は受け付けない。
    bool parse_index(const std::string& s, std::size_t& out);

    // 数値の解釈。文字列全体を使い切らなければ失敗(例: "80abc" は拒否)。
    // 例外は投げない —— CLI の不正入力で異常終了しないための入口。
    std::optional<int> parse_int(const std::string& s);
    std::optional<float> parse_float(const std::string& s);

} // namespace acr
