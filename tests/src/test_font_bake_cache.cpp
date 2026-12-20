#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/glyph_key.h"

namespace {
using manotete::engine::ui::baked_glyph;
using manotete::engine::ui::font_bake_decode;
using manotete::engine::ui::font_bake_encode;
using manotete::engine::ui::font_bake_fingerprint;
using manotete::engine::ui::font_blob;
using manotete::engine::ui::font_face;
using manotete::engine::ui::font_set;
using manotete::engine::ui::glyph_key;

font_set make_font_set(std::vector<std::uint8_t> body) {
    auto first = std::make_shared<font_blob>();
    first->bytes = std::move(body);
    auto second = std::make_shared<font_blob>();
    second->bytes = {1, 2, 3};

    return font_set{
        .body = first,
        .title = first,
        .fallback = second,
    };
}

baked_glyph make_glyph(font_face face, std::uint32_t codepoint, bool visible) {
    baked_glyph glyph;
    glyph.face = face;
    glyph.codepoint = codepoint;
    glyph.visible = visible;
    glyph.advance = 0.5F;
    glyph.width = 0.75F;
    glyph.height = 0.25F;
    glyph.bearing_x = 0.125F;
    glyph.bearing_y = 0.875F;
    glyph.texel_width = visible ? 2 : 0;
    glyph.texel_height = visible ? 1 : 0;

    glyph.texels = visible ? std::vector<std::uint8_t>{7, 200}
                           : std::vector<std::uint8_t>{};

    return glyph;
}
} // namespace

TEST_CASE("the font bake cache round-trips and refuses corruption", "[ui]") {
    using map = std::unordered_map<std::uint64_t, baked_glyph>;

    const font_set fonts = make_font_set({4, 5, 6});
    const std::uint64_t fingerprint = font_bake_fingerprint(fonts, "1.0.0");

    SECTION("the fingerprint follows the fonts and the version") {
        REQUIRE(font_bake_fingerprint(fonts, "1.0.0") == fingerprint);
        REQUIRE(font_bake_fingerprint(fonts, "1.0.1") != fingerprint);

        REQUIRE(font_bake_fingerprint(make_font_set({4, 5, 7}), "1.0.0") !=
                fingerprint);

        REQUIRE(font_bake_fingerprint(make_font_set({4, 5, 6}), "1.0.0") ==
                fingerprint);
    }

    SECTION("a round trip keeps every field of every glyph") {
        map entries;
        const baked_glyph shows = make_glyph(font_face::Title, 0x4E2D, true);
        const baked_glyph gap = make_glyph(font_face::Body, 0x20, false);

        entries.emplace(glyph_key(shows.face, shows.codepoint), shows);
        entries.emplace(glyph_key(gap.face, gap.codepoint), gap);

        const std::vector<std::uint8_t> bytes =
            font_bake_encode(fingerprint, entries);

        const map decoded =
            font_bake_decode(fingerprint, std::as_bytes(std::span{bytes}))
                .value_or(map{});

        REQUIRE(decoded.size() == 2);

        const baked_glyph &back =
            decoded.at(glyph_key(shows.face, shows.codepoint));

        REQUIRE(back.face == font_face::Title);
        REQUIRE(back.visible);
        REQUIRE(back.codepoint == 0x4E2DU);
        REQUIRE(back.advance == 0.5F);
        REQUIRE(back.width == 0.75F);
        REQUIRE(back.height == 0.25F);
        REQUIRE(back.bearing_x == 0.125F);
        REQUIRE(back.bearing_y == 0.875F);
        REQUIRE(back.texel_width == 2);
        REQUIRE(back.texel_height == 1);
        REQUIRE(back.texels == shows.texels);

        const baked_glyph &missing =
            decoded.at(glyph_key(gap.face, gap.codepoint));

        REQUIRE_FALSE(missing.visible);
        REQUIRE(missing.texels.empty());
    }

    SECTION("damaged or foreign bytes decode to nothing") {
        map entries;
        const baked_glyph glyph = make_glyph(font_face::Body, 0x41, true);

        entries.emplace(glyph_key(glyph.face, glyph.codepoint), glyph);

        const std::vector<std::uint8_t> bytes =
            font_bake_encode(fingerprint, entries);

        REQUIRE_FALSE(bytes.empty());

        REQUIRE_FALSE(
            font_bake_decode(fingerprint + 1U, std::as_bytes(std::span{bytes}))
                .has_value());

        const std::vector<std::uint8_t> truncated(bytes.begin(),
                                                  bytes.end() - 3);

        REQUIRE_FALSE(
            font_bake_decode(fingerprint, std::as_bytes(std::span{truncated}))
                .has_value());

        const std::vector<std::uint8_t> junk = {9, 8, 7, 6, 5, 4, 3, 2, 1, 0};

        REQUIRE_FALSE(
            font_bake_decode(fingerprint, std::as_bytes(std::span{junk}))
                .has_value());
    }
}
