#include <memory>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/ui/state.h"

namespace {
using manotete::game::core::delete_kind;
using manotete::game::core::game;
using manotete::game::core::package_import_job;
using manotete::game::core::package_modal;
using manotete::game::core::package_stage;
using manotete::game::ui::admit_error;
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
    error.current = 0.8F;
    REQUIRE_FALSE(dialog_released(error));
    REQUIRE_FALSE(error_dialog_idle(true, error));
    error.current = 0.0F;
    REQUIRE(dialog_released(error));
    REQUIRE(error_dialog_idle(false, error));

    game instance;
    instance.return_menu_confirm_open() = true;
    instance.delete_confirm_open() = true;
    instance.delete_type() = delete_kind::Map;
    instance.dialogs().set_error_open(true);
    instance.screens().set_cover(0.8F);
    instance.packages().set_active_modal(package_modal::Overwrite);
    instance.packages().set_import_job(std::make_unique<package_import_job>());
    instance.packages().import_job()->stage = package_stage::Import;

    instance.clear_departed_screen_dialogs();

    REQUIRE_FALSE(instance.return_menu_confirm_open());
    REQUIRE_FALSE(instance.delete_confirm_open());
    REQUIRE(instance.delete_type() == delete_kind::None);
    REQUIRE(instance.dialogs().error_open());

    REQUIRE(instance.screens().current_screen() ==
            manotete::game::core::screen::Menu);

    REQUIRE(instance.packages().active_modal() == package_modal::Overwrite);
    REQUIRE(instance.packages().import_job() != nullptr);
}
