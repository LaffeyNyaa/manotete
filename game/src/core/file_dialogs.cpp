#include "manotete/game/core/file_dialogs.h"

#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/recording/library.h"

namespace manotete::game::core {

namespace {

void set_dialog_filter(core::state &game, std::string_view filter_key,
                       const char *pattern) {
    game.dialog_filter_name = engine::i18n::tr(filter_key);
    game.dialog_filter_pattern = pattern;
    game.dialog_filter.name = game.dialog_filter_name.c_str();
    game.dialog_filter.pattern = game.dialog_filter_pattern.c_str();
}

bool begin_dialog(core::state &game, dialog_kind kind) {
    SDL_LockMutex(game.dialog_mutex);

    if (game.dialog_type != dialog_kind::None) {
        SDL_UnlockMutex(game.dialog_mutex);
        return false;
    }

    game.dialog_type = kind;
    SDL_UnlockMutex(game.dialog_mutex);
    return true;
}

void SDLCALL dialog_callback(void *userdata, const char *const *filelist,
                             int filter) {
    (void)filter;
    auto *game = static_cast<core::state *>(userdata);

    if (game == nullptr || game->dialog_mutex == nullptr) {
        return;
    }

    const bool failed = filelist == nullptr;

    SDL_LockMutex(game->dialog_mutex);

    if (failed || filelist[0] == nullptr) {
        game->dialog_type = dialog_kind::None;
    } else {
        game->dialog_path = filelist[0];
    }

    SDL_UnlockMutex(game->dialog_mutex);

    // A cancel reports an empty list, so only a NULL list is a real failure and
    // carries the SDL error worth logging.
    if (failed) {
        const char *error = SDL_GetError();

        if (error != nullptr && error[0] != '\0') {
            engine::core::log_warning(engine::i18n::key::logDialogFailed,
                                      error);
        }
    }
}

void SDLCALL save_dialog_callback(void *userdata, const char *const *filelist,
                                  int filter) {
    dialog_callback(userdata, filelist, filter);
}

} // namespace

void process_dialog_result(core::state &game) {
    if (game.dialog_mutex == nullptr) {
        return;
    }

    std::string path;
    dialog_kind kind = dialog_kind::None;
    SDL_LockMutex(game.dialog_mutex);

    if (!game.dialog_path.empty()) {
        path = std::move(game.dialog_path);
        game.dialog_path.clear();
        kind = game.dialog_type;
        game.dialog_type = dialog_kind::None;
    }

    SDL_UnlockMutex(game.dialog_mutex);

    if (path.empty()) {
        return;
    }

    if (kind == dialog_kind::ScriptImport) {
        import_script_package(game, path);
    } else if (kind == dialog_kind::ScriptExport) {
        export_script_package(game, path);
    } else if (kind == dialog_kind::VideoExport) {
        if (game.script_view != nullptr) {
            game.script_view->video_export.path = path;
        }
    } else if (kind == dialog_kind::MapImport ||
               kind == dialog_kind::CharacterImport) {
        core::start_package_import(game, path, kind);
    } else if (kind == dialog_kind::MapExport ||
               kind == dialog_kind::CharacterExport) {
        core::export_package(game, path, kind);
    } else if (kind == dialog_kind::RecordingImport) {
        if (game.recordings != nullptr) {
            game.recordings->import_package(path);
        }
    } else if (kind == dialog_kind::RecordingExport) {
        if (game.recordings != nullptr) {
            game.recordings->export_package(game.recording_export_index, path);
        }
    } else {
        editor::start_import(game, kind, path.c_str());
    }
}

void open_dialog(core::state &game, dialog_kind kind,
                 std::string_view filter_key, const char *pattern) {
    if (!begin_dialog(game, kind)) {
        return;
    }

    set_dialog_filter(game, filter_key, pattern);

    SDL_ShowOpenFileDialog(dialog_callback, &game, game.app->window(),
                           &game.dialog_filter, 1, nullptr, false);
}

void open_save_dialog(core::state &game, dialog_kind kind,
                      std::string_view filter_key, const char *pattern,
                      const std::string &suggested_name) {
    if (!begin_dialog(game, kind)) {
        return;
    }

    set_dialog_filter(game, filter_key, pattern);

#if defined(_WIN32)
    // SDL treats a bare name as SetFileName only, preserving the last folder.
    const char *default_location = suggested_name.c_str();
#else
    (void)suggested_name;
    const char *default_location = nullptr;
#endif

    SDL_ShowSaveFileDialog(save_dialog_callback, &game, game.app->window(),
                           &game.dialog_filter, 1, default_location);
}

} // namespace manotete::game::core
