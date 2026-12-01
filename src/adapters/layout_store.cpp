#include "adapters/layout_store.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace acr {

    std::string layout_file_path() {
        std::filesystem::path base;
        if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg != nullptr && xdg[0] != '\0') {
            base = xdg;
        } else if (const char* home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
            base = std::filesystem::path(home) / ".config";
        } else {
            return {};
        }
        return (base / "audio_capture_relay" / "layout").string();
    }

    std::optional<std::string> read_layout_file(const std::string& path, std::string& error) {
        if (path.empty()) return std::nullopt;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return std::nullopt;
        std::ifstream in(path);
        if (!in) {
            error = "cannot open " + path;
            return std::nullopt;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    bool write_layout_file(const std::string& path, const std::string& text, std::string& error) {
        if (path.empty()) return true;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        if (ec) {
            error = "cannot create directory for " + path + ": " + ec.message();
            return false;
        }
        std::ofstream out(path, std::ios::trunc);
        if (!out) {
            error = "cannot write " + path;
            return false;
        }
        out << text << "\n";
        return static_cast<bool>(out);
    }

} // namespace acr
