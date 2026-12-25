#include <algorithm>
#include <cstddef>
#include <ranges>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/layers.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/state.h"

namespace {
namespace play = manotete::game::play;
namespace ui = manotete::game::ui;

using play::play_layer_kind;

std::size_t count_kind(play_layer_kind kind) {
    return static_cast<std::size_t>(std::ranges::count_if(
        play::play_layer_rules, [kind](const play::play_layer_rule &rule) {
            return rule.kind == kind;
        }));
}

std::size_t count_kind_open(const ui::play_view &state, play_layer_kind kind) {
    return static_cast<std::size_t>(std::ranges::count_if(
        play::play_layer_rules,
        [&state, kind](const play::play_layer_rule &rule) {
            return rule.kind == kind && play::play_layer_open(state, rule);
        }));
}

std::size_t count_kind_visible(const ui::play_view &state,
                               play_layer_kind kind) {
    return static_cast<std::size_t>(std::ranges::count_if(
        play::play_layer_rules,
        [&state, kind](const play::play_layer_rule &rule) {
            return rule.kind == kind && play::play_layer_visible(state, rule);
        }));
}

/// The rule registered for one open flag, however the table is ordered.
const play::play_layer_rule &find_rule(bool (ui::play_view::*open)() const) {
    const auto found = std::ranges::find_if(
        play::play_layer_rules, [open](const play::play_layer_rule &rule) {
            return rule.open == open;
        });

    REQUIRE(found != play::play_layer_rules.end());
    return *found;
}
} // namespace

TEST_CASE("the play layer table drives its open, visible and kind queries",
          "[play][layers]") {
    SECTION("every layer is registered once under one kind") {
        REQUIRE(play::play_layer_rules.size() == 22);
        REQUIRE(count_kind(play_layer_kind::Panel) == 8);
        REQUIRE(count_kind(play_layer_kind::Modal) == 8);
        REQUIRE(count_kind(play_layer_kind::Menu) == 6);

        for (std::size_t left = 0; left < play::play_layer_rules.size();
             ++left) {
            for (std::size_t right = left + 1;
                 right < play::play_layer_rules.size(); ++right) {
                REQUIRE(play::play_layer_rules.at(left).open !=
                        play::play_layer_rules.at(right).open);
            }
        }
    }

    SECTION("an open flag reads through the rule it belongs to") {
        ui::play_view state;

        REQUIRE_FALSE(play::any_play_layer_open(state));
        REQUIRE_FALSE(play::any_play_layer_visible(state));

        for (const play::play_layer_rule &rule : play::play_layer_rules) {
            REQUIRE_FALSE(play::play_layer_open(state, rule));
            REQUIRE_FALSE(play::play_layer_visible(state, rule));
        }

        state.history_open() = true;

        const play::play_layer_rule &history =
            find_rule(&ui::play_view::history_open);

        const play::play_layer_rule &server =
            find_rule(&ui::play_view::server_open);

        REQUIRE(play::play_layer_open(state, history));
        REQUIRE_FALSE(play::play_layer_open(state, server));
        REQUIRE(play::any_play_layer_open(state));
        REQUIRE(play::any_play_layer_open(state, play_layer_kind::Panel));
        REQUIRE_FALSE(play::any_play_layer_open(state, play_layer_kind::Modal));
        REQUIRE_FALSE(play::any_play_layer_open(state, play_layer_kind::Menu));
        REQUIRE(play::any_play_layer_visible(state));
    }

    SECTION("a layer fading out stays visible after its flag clears") {
        ui::play_view state;
        state.history_open() = true;
        state.history().current = 1.0F;
        state.history_open() = false;
        state.history().current = 0.4F;

        const play::play_layer_rule &history =
            find_rule(&ui::play_view::history_open);

        REQUIRE_FALSE(play::play_layer_open(state, history));
        REQUIRE(play::play_layer_visible(state, history));
        REQUIRE_FALSE(play::any_play_layer_open(state));
        REQUIRE(play::any_play_layer_visible(state));

        state.history().current = 0.0F;

        REQUIRE_FALSE(play::play_layer_visible(state, history));
        REQUIRE_FALSE(play::any_play_layer_visible(state));
    }

    SECTION("one menu flag lights every menu rule because they share a fade") {
        ui::play_view state;
        state.move_menu_open() = true;

        REQUIRE(count_kind_open(state, play_layer_kind::Menu) == 1);
        // Only the open flag shows yet: the shared fade carries the other five
        // once the frame loop advances it, which the tail of this case pins.
        REQUIRE(count_kind_visible(state, play_layer_kind::Menu) == 1);
        REQUIRE(count_kind_visible(state, play_layer_kind::Panel) == 0);
        REQUIRE(play::any_play_layer_open(state, play_layer_kind::Menu));
        REQUIRE_FALSE(play::any_play_layer_open(state, play_layer_kind::Panel));

        state.move_menu_open() = false;
        state.menus().current = 1.0F;

        REQUIRE(count_kind_open(state, play_layer_kind::Menu) == 0);
        REQUIRE(count_kind_visible(state, play_layer_kind::Menu) == 6);
        REQUIRE_FALSE(play::any_play_layer_open(state));
        REQUIRE(play::any_play_layer_visible(state));
    }
}
