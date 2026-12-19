#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_layout.h"

namespace {
using manotete::engine::ui::baked_glyph;
using manotete::engine::ui::font_bake_decode;
using manotete::engine::ui::font_bake_encode;
using manotete::engine::ui::font_bake_fingerprint;
using manotete::engine::ui::font_blob;
using manotete::engine::ui::font_face;
using manotete::engine::ui::font_set;
using manotete::engine::ui::glyph_key;
using manotete::engine::ui::text_detail::text_layout;
using manotete::engine::ui::text_detail::text_offset_at;
using manotete::engine::ui::text_detail::text_row_at;
using manotete::engine::ui::text_detail::text_row_position;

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

text_layout make_layout(std::vector<std::string> lines,
                        std::vector<std::size_t> line_starts) {
    text_layout layout;
    layout.lines = std::move(lines);
    layout.line_starts = std::move(line_starts);
    return layout;
}

void check_row(const text_layout &layout, std::string_view text,
               std::size_t offset, text_row_position expected) {
    const auto position = text_row_at(layout, text, offset);
    REQUIRE(position.row == expected.row);
    REQUIRE(position.column == expected.column);
}
} // namespace

TEST_CASE("the layout maps offsets to rows and back", "[ui]") {
    SECTION("a dropped wrap space clamps the caret to the end of its row") {
        const auto layout = make_layout({"abcde", "fghij"}, {0, 6});
        const std::string_view text = "abcde fghij";

        check_row(layout, text, 0, {.row = 0, .column = 0});
        check_row(layout, text, 5, {.row = 0, .column = 5});
        check_row(layout, text, 6, {.row = 1, .column = 0});
        check_row(layout, text, 9, {.row = 1, .column = 3});
        check_row(layout, text, 100, {.row = 1, .column = 5});
        REQUIRE(text_offset_at(layout, text, {.row = 0, .column = 5}) == 5);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 0}) == 6);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 5}) == 11);
    }

    SECTION("a hard newline seals the row it ends") {
        const auto layout = make_layout({"first", "second"}, {0, 6});
        const std::string_view text = "first\nsecond";

        check_row(layout, text, 5, {.row = 0, .column = 5});
        check_row(layout, text, 6, {.row = 1, .column = 0});
        check_row(layout, text, 100, {.row = 1, .column = 6});
        REQUIRE(text_offset_at(layout, text, {.row = 0, .column = 5}) == 5);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 0}) == 6);
    }

    SECTION("wrap columns count code points while offsets stay bytes") {
        const auto layout = make_layout({"你好", "世界"}, {0, 3});
        const std::string_view text = "你好 世界";

        check_row(layout, text, 6, {.row = 0, .column = 6});
        check_row(layout, text, 7, {.row = 1, .column = 0});
        REQUIRE(text_offset_at(layout, text, {.row = 0, .column = 6}) == 6);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 0}) == 7);
    }

    SECTION("empty text and positions past the layout clamp without throwing") {
        const text_layout empty;

        check_row(empty, "", 0, {.row = 0, .column = 0});
        REQUIRE(text_offset_at(empty, "", {.row = 0, .column = 0}) == 0);
        const auto blank = make_layout({""}, {0});
        check_row(blank, "", 3, {.row = 0, .column = 0});
        REQUIRE(text_offset_at(blank, "", {.row = 0, .column = 5}) == 0);
        const auto wrapped = make_layout({"abcde", "fghij"}, {0, 6});

        REQUIRE(text_offset_at(wrapped, "abcde fghij",
                               {.row = 9, .column = 9}) == 11);
    }
}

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
