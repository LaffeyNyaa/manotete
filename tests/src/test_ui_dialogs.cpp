#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "mano/game/core/state.h"
#include "mano/game/ui/state.h"

namespace {

using mano::game::core::delete_kind;
using mano::game::core::package_import_job;
using mano::game::core::package_modal;
using mano::game::core::package_stage;
using mano::game::core::state;
using mano::game::ui::admit_error;
using mano::game::ui::card_list_state;
using mano::game::ui::character_state;
using mano::game::ui::clear_departed_screen_dialogs;
using mano::game::ui::dialog_released;
using mano::game::ui::error_admission;
using mano::game::ui::error_dialog_idle;
using mano::game::ui::error_queue_capacity;
using mano::game::ui::fade;
using mano::game::ui::latch_busy_kind;

} // namespace

TEST_CASE("a new error queues only while the dialog fades out", "[ui]") {
    REQUIRE(admit_error(false, false, 0) == error_admission::Show);
    REQUIRE(admit_error(true, true, 0) == error_admission::Drop);
    REQUIRE(admit_error(false, true, 0) == error_admission::Queue);

    REQUIRE(admit_error(false, true, error_queue_capacity - 1) ==
            error_admission::Queue);

    REQUIRE(admit_error(false, true, error_queue_capacity) ==
            error_admission::Drop);

    REQUIRE(admit_error(true, false, error_queue_capacity) ==
            error_admission::Drop);
}

TEST_CASE("the error dialog releases its snapshot only when fully closed",
          "[ui]") {
    fade error;

    error.current = 0.8f;
    error.target = 0.0f;

    REQUIRE_FALSE(error_dialog_idle(true, error));
    REQUIRE_FALSE(error_dialog_idle(false, error));

    error.current = 0.0f;

    REQUIRE_FALSE(error_dialog_idle(true, error));
    REQUIRE(error_dialog_idle(false, error));

    error.target = 1.0f;

    REQUIRE_FALSE(error_dialog_idle(false, error));
}

TEST_CASE("the busy dialog keeps the kind it opened with while fading out",
          "[ui]") {
    bool latched = false;
    bool exporting = false;

    latch_busy_kind(true, true, latched, exporting);

    REQUIRE(latched);
    REQUIRE(exporting);

    latch_busy_kind(false, false, latched, exporting);

    REQUIRE_FALSE(latched);
    REQUIRE(exporting);

    latch_busy_kind(true, false, latched, exporting);

    REQUIRE(latched);
    REQUIRE_FALSE(exporting);
}

TEST_CASE("a closed dialog releases its text once settled at zero", "[ui]") {
    fade value;

    REQUIRE(dialog_released(value));

    value.current = 1.0f;
    value.target = 0.0f;

    REQUIRE_FALSE(dialog_released(value));

    value.current = 0.0f;

    REQUIRE(dialog_released(value));

    value.target = 1.0f;

    REQUIRE_FALSE(dialog_released(value));
}

TEST_CASE("leaving a screen clears its transient dialogs", "[ui]") {
    state game;

    game.return_menu_confirm_open = true;
    game.return_menu_confirm_alpha = 0.9f;
    game.delete_confirm_open = true;
    game.delete_type = delete_kind::Map;
    game.delete_index = 3;
    game.package_modal_active = package_modal::Message;
    game.package_message = "imported";
    game.error_open = true;

    game.editor_view = std::make_unique<card_list_state>();

    game.editor_view->delete_modal.current = 0.7f;
    game.editor_view->delete_modal.target = 1.0f;
    game.editor_view->message_text = "stale";

    game.character_view = std::make_unique<character_state>();
    game.character_view->expression_modal.current = 1.0f;
    game.character_view->expression_modal.target = 1.0f;

    clear_departed_screen_dialogs(game);

    REQUIRE_FALSE(game.return_menu_confirm_open);
    REQUIRE(game.return_menu_confirm_alpha == 0.0f);
    REQUIRE_FALSE(game.delete_confirm_open);
    REQUIRE(game.delete_type == delete_kind::None);
    REQUIRE(game.delete_index == 0);
    REQUIRE(game.package_modal_active == package_modal::None);
    REQUIRE(game.package_message.empty());

    REQUIRE(game.editor_view->delete_modal.current == 0.0f);
    REQUIRE(game.editor_view->delete_modal.target == 0.0f);
    REQUIRE(game.editor_view->message_text.empty());

    REQUIRE(game.character_view->expression_modal.current == 0.0f);
    REQUIRE(game.character_view->expression_modal.target == 0.0f);

    REQUIRE(game.error_open);
}

TEST_CASE("a package decision waiting for an answer survives a screen change",
          "[ui]") {
    state game;

    game.package_modal_active = package_modal::Overwrite;
    game.package_overwrite_text = "overwrite?";

    clear_departed_screen_dialogs(game);

    REQUIRE(game.package_modal_active == package_modal::Overwrite);
    REQUIRE(game.package_overwrite_text == "overwrite?");
}

TEST_CASE("a running package import survives a screen change", "[ui]") {
    state game;

    game.package_job = std::make_unique<package_import_job>();
    game.package_job->stage = package_stage::Import;
    game.package_busy = true;

    clear_departed_screen_dialogs(game);

    REQUIRE(game.package_job != nullptr);
    REQUIRE(game.package_busy);
}
