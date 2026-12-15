#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/scale_policy.h"
#include "manotete/engine/ui/types.h"

namespace {
using manotete::engine::ui::rect;
using manotete::engine::ui::target_ui_scale;
using manotete::engine::ui::target_viewport_inset;
using manotete::engine::ui::ui_scale_boost;
using manotete::engine::ui::ui_scale_max;
using manotete::engine::ui::ui_scale_min;
using manotete::engine::ui::viewport_inset;

constexpr int phone_width = 1080;
constexpr int phone_height = 2280;
constexpr float phone_scale = 2.0F;
constexpr int phone_margin = 40;

/** The safe rectangle of the phone window with these depths protected at its
    top, bottom, left and right edges, so a case names only the edge it is
    about. */
rect protected_area(float top, float bottom = 0.0F, float left = 0.0F,
                    float right = 0.0F) {
    const auto width = static_cast<float>(phone_width);
    const auto height = static_cast<float>(phone_height);

    return {
        .x = left,
        .y = top,
        .w = width - left - right,
        .h = height - top - bottom,
    };
}

viewport_inset inset_of(const rect &area, int width = phone_width,
                        int height = phone_height, float scale = phone_scale) {
    return target_viewport_inset(area, width, height, scale);
}
} // namespace

TEST_CASE("target_ui_scale trades a boosted size for readable text", "[ui]") {
    SECTION("the reference window takes the boost") {
        REQUIRE(target_ui_scale(1280, 720) ==
                Catch::Approx(ui_scale_boost).epsilon(0.001));
    }

    SECTION("a small window stops at the floor") {
        REQUIRE(target_ui_scale(320, 180) == ui_scale_min);
    }

    SECTION("a huge window stops at the ceiling") {
        REQUIRE(target_ui_scale(8000, 4500) == ui_scale_max);
    }

    SECTION("a window with no pixels falls back to one") {
        REQUIRE(target_ui_scale(0, 0) == 1.0F);
        REQUIRE(target_ui_scale(-100, 400) == 1.0F);
    }
}

TEST_CASE("target_viewport_inset guards the edges the system covers", "[ui]") {
    SECTION("a window the system covers nowhere keeps every edge") {
        const viewport_inset inset = inset_of(protected_area(0.0F));

        REQUIRE(inset.left == 0);
        REQUIRE(inset.top == 0);
        REQUIRE(inset.right == 0);
        REQUIRE(inset.bottom == 0);
    }

    SECTION("a deeper notch wins over the margin and lifts the rest to it") {
        const viewport_inset inset = inset_of(protected_area(90.0F, 60.0F));

        REQUIRE(inset.top == 90);
        REQUIRE(inset.bottom == 60);
        REQUIRE(inset.left == phone_margin);
        REQUIRE(inset.right == phone_margin);
    }

    SECTION("a shallower bar still keeps the margin") {
        const viewport_inset inset = inset_of(protected_area(20.0F));

        REQUIRE(inset.top == phone_margin);
        REQUIRE(inset.bottom == phone_margin);
        REQUIRE(inset.left == phone_margin);
    }

    SECTION("a rectangle that describes nothing protects nothing") {
        const viewport_inset empty = inset_of({});

        REQUIRE(empty.top == 0);
        REQUIRE(empty.bottom == 0);

        const rect outside{
            .x = 0.0F,
            .y = 0.0F,
            .w = static_cast<float>(phone_width) + 10.0F,
            .h = static_cast<float>(phone_height),
        };

        const viewport_inset inset = inset_of(outside);

        REQUIRE(inset.left == 0);
        REQUIRE(inset.bottom == 0);
    }

    SECTION("no axis loses more than a quarter of itself") {
        const rect sliver{
            .x = 0.0F,
            .y = 60.0F,
            .w = 100.0F,
            .h = 40.0F,
        };

        const viewport_inset inset = inset_of(sliver, 100, 100, 1.0F);

        REQUIRE(inset.top == 25);
        REQUIRE(inset.left == 20);
        REQUIRE(inset.right == 20);
        REQUIRE(inset.bottom == 20);
    }

    SECTION("a frame with no pixels keeps its edges") {
        const viewport_inset inset =
            inset_of(protected_area(90.0F), 0, 0, 1.0F);

        REQUIRE(inset.left == 0);
        REQUIRE(inset.top == 0);
        REQUIRE(inset.right == 0);
        REQUIRE(inset.bottom == 0);
    }
}
