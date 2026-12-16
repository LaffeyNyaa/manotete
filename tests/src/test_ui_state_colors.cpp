#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace {
using manotete::engine::ui::color;
using manotete::engine::ui::rgb;
using manotete::engine::ui::widget_detail::face_color;
using manotete::engine::ui::widget_detail::face_steps;
using manotete::engine::ui::widget_detail::state_shares;
using manotete::engine::ui::widget_detail::text_color;
using manotete::engine::ui::widget_detail::text_steps;
} // namespace

TEST_CASE("state colors climb one ladder and sink on press", "[ui]") {
    const text_steps steps{
        .rest = rgb(0x404040),
        .hover = rgb(0x808080),
        .lit = rgb(0xC0C0C0),
    };

    const face_steps faces{
        .rest = rgb(0x202020),
        .hover = rgb(0x505050),
        .lit = rgb(0x707070),
        .press = rgb(0x101010),
    };

    const auto brightness = [](const color &value) {
        return static_cast<float>(value.r) + static_cast<float>(value.g) +
               static_cast<float>(value.b);
    };

    const auto is = [](const color &value, const color &want) {
        REQUIRE(value.r == Catch::Approx(want.r));
        REQUIRE(value.g == Catch::Approx(want.g));
        REQUIRE(value.b == Catch::Approx(want.b));
    };

    SECTION("hover climbs and never dips below its rest step") {
        const float floor_level = brightness(steps.rest);
        float previous = floor_level;

        for (int index = 1; index <= 10; ++index) {
            const float share = static_cast<float>(index) / 10.0F;

            const float reached =
                brightness(text_color(steps, {.hover = share}));

            REQUIRE(reached >= previous);
            REQUIRE(reached >= floor_level);
            previous = reached;
        }

        is(text_color(steps, {}), steps.rest);
        is(text_color(steps, {.hover = 1.0F}), steps.hover);
    }

    SECTION("selection owns the top step instead of adding to hover") {
        is(text_color(steps, {.select = 1.0F}), steps.lit);
        is(text_color(steps, {.hover = 1.0F, .select = 1.0F}), steps.lit);
        is(text_color(steps, {.select = 0.5F}), steps.hover);
    }

    SECTION("a press sinks the label one step down the ladder") {
        is(text_color(steps, {.hover = 1.0F, .press = 1.0F}), steps.rest);
        is(text_color(steps, {.select = 1.0F, .press = 1.0F}), steps.hover);

        const float lifted = brightness(text_color(steps, {.hover = 1.0F}));

        for (int index = 1; index <= 10; ++index) {
            const state_shares held{
                .hover = 1.0F,
                .press = static_cast<float>(index) / 10.0F,
            };

            REQUIRE(brightness(text_color(steps, held)) <= lifted);
        }
    }

    SECTION("a filled control still shows its press once selected") {
        is(face_color(faces, {}), faces.rest);
        is(face_color(faces, {.hover = 1.0F}), faces.hover);
        is(face_color(faces, {.select = 1.0F}), faces.lit);

        const color held =
            face_color(faces, {.hover = 1.0F, .select = 1.0F, .press = 1.0F});

        is(held, faces.press);
        is(face_color(faces, {.select = 1.0F, .press = 1.0F}), faces.press);
    }
}
