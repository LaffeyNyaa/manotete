#include <memory>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/core/state.h"
#include "manotete/game/ui/state.h"

namespace {

using manotete::game::core::delete_kind;
using manotete::game::core::package_import_job;
using manotete::game::core::package_modal;
using manotete::game::core::package_stage;
using manotete::game::core::state;
using manotete::game::ui::admit_error;
using manotete::game::ui::card_list_state;
using manotete::game::ui::character_state;
using manotete::game::ui::clear_departed_screen_dialogs;
using manotete::game::ui::dialog_released;
using manotete::game::ui::error_admission;
using manotete::game::ui::error_dialog_idle;
using manotete::game::ui::error_queue_capacity;
using manotete::game::ui::fade;

} // namespace

TEST_CASE("a departing screen keeps decisions, jobs and bounded errors",
          "[ui]") {
    REQUIRE(admit_error(false, false, 0) == error_admission::Show);
    REQUIRE(admit_error(true, true, 0) == error_admission::Drop);
    REQUIRE(admit_error(false, true, 0) == error_admission::Queue);

    REQUIRE(admit_error(false, true, error_queue_capacity) ==
            error_admission::Drop);

    fade error;
    error.current = 0.8f;
    REQUIRE_FALSE(dialog_released(error));
    REQUIRE_FALSE(error_dialog_idle(true, error));
    error.current = 0.0f;
    REQUIRE(dialog_released(error));
    REQUIRE(error_dialog_idle(false, error));

    state game;
    game.return_menu_confirm_open = true;
    game.delete_confirm_open = true;
    game.delete_type = delete_kind::Map;
    game.error_open = true;
    game.editor_view = std::make_unique<card_list_state>();
    game.editor_view->delete_modal.current = 0.7f;
    game.character_view = std::make_unique<character_state>();
    game.character_view->expression_modal.current = 1.0f;
    game.package_modal_active = package_modal::Overwrite;
    game.package_job = std::make_unique<package_import_job>();
    game.package_job->stage = package_stage::Import;
    clear_departed_screen_dialogs(game);
    REQUIRE_FALSE(game.return_menu_confirm_open);
    REQUIRE_FALSE(game.delete_confirm_open);
    REQUIRE(game.delete_type == delete_kind::None);
    REQUIRE(game.editor_view->delete_modal.current == 0.0f);
    REQUIRE(game.character_view->expression_modal.current == 0.0f);
    REQUIRE(game.error_open);
    REQUIRE(game.package_modal_active == package_modal::Overwrite);
    REQUIRE(game.package_job != nullptr);
}
