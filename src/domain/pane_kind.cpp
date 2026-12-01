#include "domain/pane_kind.h"

namespace acr {

    bool is_visualizer(PaneKind k) {
        return k != PaneKind::Meters && k != PaneKind::Details;
    }

    PaneKind next_visualizer(PaneKind k) {
        switch (k) {
        case PaneKind::Waveform: return PaneKind::Scope;
        case PaneKind::Scope: return PaneKind::Lissajous;
        case PaneKind::Lissajous: return PaneKind::Pan;
        case PaneKind::Pan: return PaneKind::Spectrum;
        case PaneKind::Spectrum: return PaneKind::Waveform;
        case PaneKind::Meters:
        case PaneKind::Details: break;
        }
        return k;
    }

    PaneKind next_pane_kind(PaneKind k) {
        switch (k) {
        case PaneKind::Meters: return PaneKind::Details;
        case PaneKind::Details: return PaneKind::Waveform;
        case PaneKind::Waveform: return PaneKind::Scope;
        case PaneKind::Scope: return PaneKind::Lissajous;
        case PaneKind::Lissajous: return PaneKind::Pan;
        case PaneKind::Pan: return PaneKind::Spectrum;
        case PaneKind::Spectrum: break;
        }
        return PaneKind::Meters;
    }

    const char* pane_kind_name(PaneKind k) {
        switch (k) {
        case PaneKind::Meters: return "meters";
        case PaneKind::Details: return "details";
        case PaneKind::Waveform: return "waveform";
        case PaneKind::Scope: return "scope";
        case PaneKind::Lissajous: return "lissajous";
        case PaneKind::Pan: return "pan";
        case PaneKind::Spectrum: break;
        }
        return "spectrum";
    }

    std::optional<PaneKind> parse_pane_kind(const std::string& s) {
        if (s == "meters") return PaneKind::Meters;
        if (s == "details") return PaneKind::Details;
        if (s == "waveform") return PaneKind::Waveform;
        if (s == "scope") return PaneKind::Scope;
        if (s == "lissajous") return PaneKind::Lissajous;
        if (s == "pan") return PaneKind::Pan;
        if (s == "spectrum") return PaneKind::Spectrum;
        return std::nullopt;
    }

    std::optional<PaneKind> pane_kind_of(ViewKind v) {
        switch (v) {
        case ViewKind::Waveform: return PaneKind::Waveform;
        case ViewKind::Scope: return PaneKind::Scope;
        case ViewKind::Lissajous: return PaneKind::Lissajous;
        case ViewKind::Pan: return PaneKind::Pan;
        case ViewKind::Spectrum: return PaneKind::Spectrum;
        case ViewKind::Hidden: break;
        }
        return std::nullopt;
    }

} // namespace acr
