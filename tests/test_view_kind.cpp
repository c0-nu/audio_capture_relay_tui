#include "domain/view_kind.h"

#include <catch2/catch_test_macros.hpp>

using namespace acr;

TEST_CASE("v は 波形 -> オシロ -> リサージュ -> スペクトラム -> 非表示 -> 波形 と巡回する", "[view]") {
    CHECK(next_view(ViewKind::Waveform) == ViewKind::Scope);
    CHECK(next_view(ViewKind::Scope) == ViewKind::Lissajous);
    CHECK(next_view(ViewKind::Lissajous) == ViewKind::Spectrum);
    CHECK(next_view(ViewKind::Spectrum) == ViewKind::Hidden);
    CHECK(next_view(ViewKind::Hidden) == ViewKind::Waveform);
}

TEST_CASE("表示名と解釈は往復する", "[view]") {
    for (ViewKind v : {ViewKind::Waveform, ViewKind::Scope, ViewKind::Lissajous, ViewKind::Spectrum, ViewKind::Hidden}) {
        const auto parsed = parse_view_kind(view_kind_name(v));
        REQUIRE(parsed.has_value());
        CHECK(*parsed == v);
    }
    CHECK_FALSE(parse_view_kind("spectrogram").has_value());
    CHECK_FALSE(parse_view_kind("").has_value());
}
