#include "domain/text_util.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace acr {

    namespace {

        // UTF-8 の先頭バイトから、その文字のバイト長を返す。
        std::size_t utf8_step(unsigned char c) {
            if ((c & 0xE0) == 0xC0) return 2;
            if ((c & 0xF0) == 0xE0) return 3;
            if ((c & 0xF8) == 0xF0) return 4;
            return 1;
        }

        // pos から 1 文字読む。壊れた列は 1 バイトを 1 文字として扱う(落とさない)。
        char32_t utf8_decode(const std::string& s, std::size_t pos, std::size_t& step) {
            const auto c0 = static_cast<unsigned char>(s[pos]);
            step = std::min(utf8_step(c0), s.size() - pos);
            if (step == 1) return c0;
            char32_t cp = c0 & (step == 2 ? 0x1F : step == 3 ? 0x0F : 0x07);
            for (std::size_t i = 1; i < step; ++i) {
                cp = (cp << 6) | (static_cast<unsigned char>(s[pos + i]) & 0x3F);
            }
            return cp;
        }

        // 1 文字のセル幅。East Asian Width の W / F と、よく出る絵文字の範囲を 2 とする。
        // wcwidth() はロケール次第で答えが変わるので使わない(テストで再現できなくなる)。
        int codepoint_width(char32_t cp) {
            if ((cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x200B && cp <= 0x200F)
                || (cp >= 0xFE00 && cp <= 0xFE0F)) {
                return 0; // 結合文字・ゼロ幅・異体字セレクタ
            }
            const bool wide =
                (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0x303E)
                || (cp >= 0x3041 && cp <= 0x33FF) || (cp >= 0x3400 && cp <= 0x4DBF)
                || (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0xA000 && cp <= 0xA4CF)
                || (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF)
                || (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFF60)
                || (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1F64F)
                || (cp >= 0x1F900 && cp <= 0x1F9FF) || (cp >= 0x20000 && cp <= 0x3FFFD);
            return wide ? 2 : 1;
        }

        // limit セルを超えない位置まで、文字境界で進んだバイト数を返す。
        std::size_t prefix_len_for_width(const std::string& s, int limit) {
            std::size_t cut = 0;
            int used = 0;
            while (cut < s.size()) {
                std::size_t step = 1;
                const int w = codepoint_width(utf8_decode(s, cut, step));
                if (used + w > limit) break;
                used += w;
                cut += step;
            }
            return cut;
        }

    } // namespace

    std::string safe(const char* s) {
        return s ? std::string{s} : std::string{};
    }

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    }

    int display_width(const std::string& s) {
        int width = 0;
        for (std::size_t pos = 0; pos < s.size();) {
            std::size_t step = 1;
            width += codepoint_width(utf8_decode(s, pos, step));
            pos += step;
        }
        return width;
    }

    std::string shorten(const std::string& s, int max_cells) {
        if (max_cells <= 0) return "";
        if (display_width(s) <= max_cells) return s;
        if (max_cells <= 3) return s.substr(0, prefix_len_for_width(s, max_cells));
        return s.substr(0, prefix_len_for_width(s, max_cells - 3)) + "...";
    }

    std::optional<int> parse_int(const std::string& s) {
        try {
            std::size_t pos = 0;
            int v = std::stoi(s, &pos);
            if (pos != s.size()) return std::nullopt;
            return v;
        } catch (...) {
            return std::nullopt;
        }
    }

    std::optional<float> parse_float(const std::string& s) {
        try {
            std::size_t pos = 0;
            float v = std::stof(s, &pos);
            if (pos != s.size()) return std::nullopt;
            if (!std::isfinite(v)) return std::nullopt;
            return v;
        } catch (...) {
            return std::nullopt;
        }
    }

    bool parse_index(const std::string& s, std::size_t& out) {
        if (s.empty()) return false;
        for (char c : s) {
            if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        }
        try {
            out = static_cast<std::size_t>(std::stoull(s));
            return true;
        } catch (...) {
            return false;
        }
    }

} // namespace acr
