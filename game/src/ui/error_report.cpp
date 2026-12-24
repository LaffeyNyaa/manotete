#include "manotete/game/ui/error_report.h"

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::platform::file::file_failure;
using engine::platform::file::file_operation;

std::string format_path(std::string_view text, const std::string &path) {
    try {
        return std::vformat(text, std::make_format_args(path));
    } catch (const std::format_error &) {
        // A template without a usable placeholder still shows its own text.
        return std::string{text};
    }
}

std::string_view failure_message_key(file_operation operation) {
    switch (operation) {
    case file_operation::Write:
        return engine::i18n::key::errFileWrite;
    case file_operation::Remove:
        return engine::i18n::key::errFileRemove;
    case file_operation::MakeDir:
        return engine::i18n::key::errFileMkdir;
    case file_operation::Copy:
        return engine::i18n::key::errFileCopy;
    }

    return engine::i18n::key::errFileOperation;
}
} // namespace

void ui::screen_host::show_error(std::string title, std::string message) const {
    core::game &game = owner();

    if (game.overlays() == nullptr) {
        game.overlays_slot() = std::make_unique<overlay_state>();
    }

    overlay_state &state = *game.overlays();

    switch (admit_error(game.dialogs().error_open(), state.error.visible(),
                        state.error_queue.size())) {
    case error_admission::Drop:
        return;
    case error_admission::Queue:
        state.error_queue.push_back(
            {.title = std::move(title), .message = std::move(message)});

        return;
    case error_admission::Show:
        state.error_title = std::move(title);
        state.error_message = std::move(message);
        game.dialogs().set_error_open(true);
        return;
    }
}

void ui::screen_host::pump_file_failures() const {
    core::game &game = owner();

    while (const std::optional<file_failure> failure =
               engine::platform::file::failure_queue::take_failure()) {
        game.screens_ui().show_error(
            std::string(engine::i18n::tr(engine::i18n::key::errFileOperation)),
            format_path(
                engine::i18n::tr(failure_message_key(failure->operation)),
                failure->path));
    }
}
} // namespace manotete::game::ui
