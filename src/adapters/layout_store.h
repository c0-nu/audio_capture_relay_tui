#pragma once

// 枠のレイアウトの保存先(ファイル)。中身の形式は domain/pane_set が決め、ここは読み書きだけ。
#include <optional>
#include <string>

namespace acr {

    // $XDG_CONFIG_HOME/audio_capture_relay/layout、無ければ $HOME/.config/audio_capture_relay/layout。
    // どちらの環境変数も無ければ空(保存しない)。
    std::string layout_file_path();

    // ファイルが無いのは正常(初回)なので nullopt だけ返す。読めないときは error に理由を入れる。
    std::optional<std::string> read_layout_file(const std::string& path, std::string& error);

    // ディレクトリが無ければ作る。
    bool write_layout_file(const std::string& path, const std::string& text, std::string& error);

} // namespace acr
