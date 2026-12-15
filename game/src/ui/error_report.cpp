#include "manotete/game/ui/error_report.h"

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/state.h"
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

void show_error(core::state &game, std::string title, std::string message) {
    if (game.overlays == nullptr) {
        game.overlays = std::make_unique<overlay_state>();
    }

    overlay_state &state = *game.overlays;

    switch (admit_error(game.error_open, state.error.current > 0.0F,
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
        game.error_open = true;
        return;
    }
}

void pump_file_failures(core::state &game) {
    while (const std::optional<file_failure> failure =
               engine::platform::file::take_failure()) {
        show_error(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::errFileOperation)),
            format_path(
                engine::i18n::tr(failure_message_key(failure->operation)),
                failure->path));
    }
}
} // namespace manotete::game::ui
