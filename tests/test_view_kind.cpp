#include "domain/view_kind.h"

#include <catch2/catch_test_macros.hpp>

using namespace acr;

TEST_CASE("表示名と解釈は往復する", "[view]") {
    for (ViewKind v : {ViewKind::Waveform, ViewKind::Scope, ViewKind::Lissajous, ViewKind::Pan, ViewKind::Spectrum, ViewKind::Hidden}) {
        const auto parsed = parse_view_kind(view_kind_name(v));
        REQUIRE(parsed.has_value());
        CHECK(*parsed == v);
    }
    CHECK_FALSE(parse_view_kind("spectrogram").has_value());
    CHECK_FALSE(parse_view_kind("").has_value());
}
