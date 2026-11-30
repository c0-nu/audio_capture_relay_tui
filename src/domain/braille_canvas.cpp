#include "domain/braille_canvas.h"

#include <cstdint>

namespace acr {

    namespace {

        constexpr unsigned char DOT_MAP[4][2] = {
            {0x01, 0x08}, // dots 1,4
            {0x02, 0x10}, // dots 2,5
            {0x04, 0x20}, // dots 3,6
            {0x40, 0x80}  // dots 7,8
        };

    } // namespace

    void braille_begin(BrailleBuffer& buf, int cols, int rows) {
        if (cols <= 0 || rows <= 0) {
            buf.cells.clear();
            buf.lines.clear();
            return;
        }
        buf.cells.assign(static_cast<std::size_t>(rows) * static_cast<std::size_t>(cols), 0);
        buf.lines.resize(static_cast<std::size_t>(rows));
    }

    void braille_plot(BrailleBuffer& buf, int cols, int rows, int x, int y) {
        if (x < 0 || y < 0 || x >= cols * 2 || y >= rows * 4) return;
        const std::size_t cell = static_cast<std::size_t>(y / 4) * static_cast<std::size_t>(cols)
                               + static_cast<std::size_t>(x / 2);
        if (cell >= buf.cells.size()) return;
        buf.cells[cell] |= DOT_MAP[y % 4][x % 2];
    }

    void braille_finish(BrailleBuffer& buf, int cols, int rows) {
        if (cols <= 0 || rows <= 0) return;
        buf.lines.resize(static_cast<std::size_t>(rows));
        for (int y = 0; y < rows; ++y) {
            std::string& line = buf.lines[static_cast<std::size_t>(y)];
            line.clear();
            line.reserve(static_cast<std::size_t>(cols) * 3);

            for (int x = 0; x < cols; ++x) {
                const std::uint32_t code = 0x2800u
                                         + buf.cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(cols)
                                                     + static_cast<std::size_t>(x)];
                line.push_back(static_cast<char>(0xE0 | ((code >> 12) & 0x0F)));
                line.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                line.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            }
        }
    }

} // namespace acr
