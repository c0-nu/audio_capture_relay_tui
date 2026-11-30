#include "domain/view_kind.h"

namespace acr {

    ViewKind next_view(ViewKind v) {
        switch (v) {
        case ViewKind::Waveform: return ViewKind::Scope;
        case ViewKind::Scope: return ViewKind::Hidden;
        case ViewKind::Hidden: break;
        }
        return ViewKind::Waveform;
    }

    const char* view_kind_name(ViewKind v) {
        switch (v) {
        case ViewKind::Waveform: return "waveform";
        case ViewKind::Scope: return "scope";
        case ViewKind::Hidden: break;
        }
        return "none";
    }

    std::optional<ViewKind> parse_view_kind(const std::string& s) {
        if (s == "waveform") return ViewKind::Waveform;
        if (s == "scope") return ViewKind::Scope;
        if (s == "none") return ViewKind::Hidden;
        return std::nullopt;
    }

} // namespace acr
