#include "domain/view_kind.h"

namespace acr {

    const char* view_kind_name(ViewKind v) {
        switch (v) {
        case ViewKind::Waveform: return "waveform";
        case ViewKind::Scope: return "scope";
        case ViewKind::Lissajous: return "lissajous";
        case ViewKind::Pan: return "pan";
        case ViewKind::Spectrum: return "spectrum";
        case ViewKind::Hidden: break;
        }
        return "none";
    }

    std::optional<ViewKind> parse_view_kind(const std::string& s) {
        if (s == "waveform") return ViewKind::Waveform;
        if (s == "scope") return ViewKind::Scope;
        if (s == "lissajous") return ViewKind::Lissajous;
        if (s == "pan") return ViewKind::Pan;
        if (s == "spectrum") return ViewKind::Spectrum;
        if (s == "none") return ViewKind::Hidden;
        return std::nullopt;
    }

} // namespace acr
