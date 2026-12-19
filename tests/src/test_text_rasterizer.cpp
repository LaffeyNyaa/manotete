#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/types.h"

namespace {
namespace ui = manotete::engine::ui;

std::shared_ptr<const ui::font_blob> garbage_blob() {
    auto blob = std::make_shared<ui::font_blob>();
    blob->bytes = std::vector<std::uint8_t>(64, 0xEE);
    return blob;
}
} // namespace

TEST_CASE("a rasterizer only opens on a font set with a body face",
          "[ui][text_rasterizer]") {
    // Baking, the advances and the face roles all need a real face, and the
    // files come off the device, so nothing past the constructor is reachable
    // from a test.
    SECTION("a missing font set is refused before any face is opened") {
        REQUIRE_THROWS_AS(ui::text_rasterizer{nullptr}, std::runtime_error);

        REQUIRE_THROWS_AS(ui::text_rasterizer{std::make_shared<ui::font_set>()},
                          std::runtime_error);
    }

    SECTION("bytes that are not a font leave no rasterizer behind") {
        const ui::font_set fonts{
            .body = garbage_blob(),
            .title = garbage_blob(),
            .fallback = garbage_blob(),
        };

        REQUIRE_THROWS_AS(
            ui::text_rasterizer{std::make_shared<ui::font_set>(fonts)},
            std::runtime_error);

        const ui::font_set titled{
            .body = nullptr,
            .title = garbage_blob(),
            .fallback = garbage_blob(),
        };

        REQUIRE_THROWS_AS(
            ui::text_rasterizer{std::make_shared<ui::font_set>(titled)},
            std::runtime_error);
    }

    SECTION("a rejected bake starts from an empty glyph") {
        ui::baked_glyph glyph;

        REQUIRE_FALSE(glyph.visible);
        REQUIRE(glyph.codepoint == 0);
        REQUIRE(glyph.texels.empty());
        REQUIRE(glyph.texel_width == 0);
        REQUIRE(glyph.advance == 0.0F);
        REQUIRE(glyph.face == ui::font_face::Body);
    }

    SECTION("the bake size and spread are the cache the two share") {
        // Both numbers feed the fingerprint of the baked-glyph disk cache, so a
        // change has to retire the cache rather than draw glyphs at two sizes.
        REQUIRE(ui::bake_pixels_per_em == 48);
        REQUIRE(ui::spread_texels == 6);
    }
}
