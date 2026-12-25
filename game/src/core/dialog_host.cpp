#include "manotete/game/core/dialog_host.h"

#include <exception>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
namespace {
/// A dialog's localized filter label and the extension pattern it maps to,
/// bundled so a swapped pair cannot compile.
struct dialog_filter_source {
    std::string_view name_key;
    std::string_view pattern;
};

/// A dialog the callback finished, bundled so a picked path never travels
/// without the job it was picked for.
struct dialog_result {
    std::string path;
    dialog_kind kind = dialog_kind::None;
};
} // namespace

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

struct dialog_host::impl {
    game *owner;
    SDL_Mutex *dialog_mutex = nullptr;
    std::string dialog_path;
    std::string dialog_filter_name;
    std::string dialog_filter_pattern;
    SDL_DialogFileFilter dialog_filter{};
    dialog_kind dialog_type = dialog_kind::None;
    bool error_open = false;

    explicit impl(game &owner_ref)
        : owner(&owner_ref), dialog_mutex(SDL_CreateMutex()) {
        if (dialog_mutex == nullptr) {
            const char *error = SDL_GetError();

            throw std::runtime_error(
                std::string("failed to create dialog mutex: ") +
                (error != nullptr ? error : ""));
        }
    }

    ~impl() {
        if (dialog_mutex != nullptr) {
            SDL_DestroyMutex(dialog_mutex);
            dialog_mutex = nullptr;
        }
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    void set_dialog_filter(const dialog_filter_source &source) {
        dialog_filter_name.assign(engine::i18n::tr(source.name_key));
        dialog_filter_pattern.assign(source.pattern);
        dialog_filter.name = dialog_filter_name.c_str();
        dialog_filter.pattern = dialog_filter_pattern.c_str();
    }

    bool begin_dialog(dialog_kind kind) {
        SDL_LockMutex(dialog_mutex);

        if (dialog_type != dialog_kind::None) {
            SDL_UnlockMutex(dialog_mutex);
            return false;
        }

        dialog_type = kind;
        SDL_UnlockMutex(dialog_mutex);
        return true;
    }

    void release_dialog() {
        SDL_LockMutex(dialog_mutex);
        dialog_type = dialog_kind::None;
        dialog_path.clear();
        SDL_UnlockMutex(dialog_mutex);
    }

    bool prepare_dialog(dialog_kind kind, std::string_view filter_key,
                        std::string_view pattern) {
        if (!begin_dialog(kind)) {
            return false;
        }

        try {
            set_dialog_filter({.name_key = filter_key, .pattern = pattern});
        } catch (...) {
            release_dialog();
            throw;
        }

        return true;
    }

    static void SDLCALL dialog_callback(void *userdata,
                                        const char *const *filelist,
                                        int filter) {
        (void)filter;
        auto *self = static_cast<impl *>(userdata);

        if (self == nullptr || self->dialog_mutex == nullptr) {
            return;
        }

        const bool failed = filelist == nullptr;

        SDL_LockMutex(self->dialog_mutex);

        if (failed || *filelist == nullptr || **filelist == '\0') {
            self->dialog_type = dialog_kind::None;
            self->dialog_path.clear();
        } else {
            try {
                self->dialog_path.assign(*filelist);
            } catch (...) {
                self->dialog_type = dialog_kind::None;
                self->dialog_path.clear();
            }
        }

        SDL_UnlockMutex(self->dialog_mutex);

        // A cancel reports an empty list, so only a NULL list is a real failure
        // and carries the SDL error worth logging.
        if (failed) {
            const char *error = SDL_GetError();

            if (error != nullptr && *error != '\0') {
                try {
                    engine::core::log_warning(
                        engine::i18n::key::logDialogFailed, error);
                } catch (...) {
                    [[maybe_unused]] const std::exception_ptr ignored =
                        std::current_exception();
                }
            }
        }
    }

    static void SDLCALL save_dialog_callback(void *userdata,
                                             const char *const *filelist,
                                             int filter) {
        dialog_callback(userdata, filelist, filter);
    }

    /// Takes the path and the job of the dialog the callback finished, under
    /// the lock that guards both.
    [[nodiscard]] dialog_result take_dialog_result() {
        dialog_result result;

        if (dialog_mutex == nullptr) {
            return result;
        }

        SDL_LockMutex(dialog_mutex);

        if (dialog_type != dialog_kind::None) {
            if (!dialog_path.empty()) {
                result.path = std::move(dialog_path);
                dialog_path.clear();
                result.kind = dialog_type;
                dialog_type = dialog_kind::None;
            }
        } else {
            dialog_path.clear();
        }

        SDL_UnlockMutex(dialog_mutex);

        return result;
    }

    /// Starts the job one finished dialog asked for; the path is never empty.
    void start_dialog_job(dialog_kind kind, const std::string &path) const {
        if (kind == dialog_kind::ScriptImport) {
            owner->import_script_package(path);
        } else if (kind == dialog_kind::ScriptExport) {
            owner->export_script_package(path);
        } else if (kind == dialog_kind::VideoExport) {
            ui::script_state *view = owner->script_view();

            if (view != nullptr) {
                view->video_export.path = path;
            }
        } else if (kind == dialog_kind::MapImport ||
                   kind == dialog_kind::CharacterImport) {
            owner->packages().start_import(path, kind);
        } else if (kind == dialog_kind::MapExport ||
                   kind == dialog_kind::CharacterExport) {
            owner->packages().export_package(path, kind);
        } else if (kind == dialog_kind::RecordingImport) {
            recording::library *library = owner->recordings().library();

            if (library != nullptr) {
                library->import_package(path);
            }
        } else if (kind == dialog_kind::RecordingExport) {
            recording::library *library = owner->recordings().library();

            if (library != nullptr) {
                library->export_package(
                    owner->recordings().recording_export_index(), path);
            }
        } else if (kind == dialog_kind::ItemImage) {
            play::driver *active = owner->active_play_driver();

            play::room_driver *driver =
                active != nullptr ? active->as_room_driver() : nullptr;

            if (driver != nullptr) {
                driver->submit_item_image(path);
            }
        } else {
            owner->start_import(kind, path);
        }
    }

    void process_dialog_result() {
        const dialog_result result = take_dialog_result();

        if (result.path.empty()) {
            return;
        }

        start_dialog_job(result.kind, result.path);
    }

    void open_dialog(dialog_kind kind, std::string_view filter_key,
                     std::string_view pattern) {
        if (!prepare_dialog(kind, filter_key, pattern)) {
            return;
        }

        SDL_ShowOpenFileDialog(dialog_callback, this, owner->app()->window(),
                               &dialog_filter, 1, nullptr, false);
    }

    void open_save_dialog(dialog_kind kind, std::string_view filter_key,
                          std::string_view pattern,
                          const std::string &suggested_name) {
        if (!prepare_dialog(kind, filter_key, pattern)) {
            return;
        }

#ifdef _WIN32
        // SDL treats a bare name as SetFileName only, preserving the last
        // folder.
        const char *const default_location = suggested_name.c_str();
#else
        (void)suggested_name;
        const char *const default_location = nullptr;
#endif

        SDL_ShowSaveFileDialog(save_dialog_callback, this,
                               owner->app()->window(), &dialog_filter, 1,
                               default_location);
    }

    void show_error(std::string title, std::string message) {
        std::unique_ptr<ui::overlay_state> &overlays = owner->overlays_slot();

        if (overlays == nullptr) {
            overlays = std::make_unique<ui::overlay_state>();
        }

        switch (ui::admit_error(error_open, overlays->error.visible(),
                                overlays->error_queue.size())) {
        case ui::error_admission::Drop:
            return;
        case ui::error_admission::Queue:
            overlays->error_queue.push_back(
                {.title = std::move(title), .message = std::move(message)});

            return;
        case ui::error_admission::Show:
            overlays->error_title = std::move(title);
            overlays->error_message = std::move(message);
            error_open = true;
            return;
        }
    }

    void pump_file_failures() {
        while (const std::optional<file_failure> failure =
                   engine::platform::file::failure_queue::take_failure()) {
            show_error(std::string(engine::i18n::tr(
                           engine::i18n::key::errFileOperation)),
                       format_path(engine::i18n::tr(
                                       failure_message_key(failure->operation)),
                                   failure->path));
        }
    }
};

dialog_host::dialog_host(game &owner) : impl_(std::make_unique<impl>(owner)) {}

dialog_host::~dialog_host() = default;

void dialog_host::open_dialog(dialog_kind kind, std::string_view filter_key,
                              std::string_view pattern) {
    impl_->open_dialog(kind, filter_key, pattern);
}

void dialog_host::open_save_dialog(dialog_kind kind,
                                   std::string_view filter_key,
                                   std::string_view pattern,
                                   const std::string &suggested_name) {
    impl_->open_save_dialog(kind, filter_key, pattern, suggested_name);
}

void dialog_host::process_dialog_result() { impl_->process_dialog_result(); }

void dialog_host::show_error(std::string title, std::string message) {
    impl_->show_error(std::move(title), std::move(message));
}

void dialog_host::pump_file_failures() { impl_->pump_file_failures(); }

bool dialog_host::error_open() const { return impl_->error_open; }

void dialog_host::set_error_open(bool value) { impl_->error_open = value; }

SDL_Mutex *dialog_host::mutex() const { return impl_->dialog_mutex; }

dialog_kind dialog_host::active_kind() const { return impl_->dialog_type; }

void dialog_host::set_active_kind(dialog_kind kind) {
    impl_->dialog_type = kind;
}

std::string &dialog_host::path() { return impl_->dialog_path; }

std::string &dialog_host::filter_name() { return impl_->dialog_filter_name; }

std::string &dialog_host::filter_pattern() {
    return impl_->dialog_filter_pattern;
}

SDL_DialogFileFilter &dialog_host::filter() { return impl_->dialog_filter; }
} // namespace manotete::game::core
