#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <ranges>
#include <string>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
namespace {
void show_script_message(core::state &game, std::string message) {
    if (game.script_view == nullptr) {
        game.script_view = std::make_unique<ui::script_state>();
    }

    game.script_view->message = std::move(message);
    game.script_view->message_modal.sync(true);
}

/// The script the export acts on: the editor's selection while editing it,
/// otherwise the one the list last synced.
std::size_t export_script_index(const core::state &game) {
    std::size_t index = game.script_editor.script_index;

    if (game.script_view != nullptr &&
        game.script_view->synced_script.has_value()) {
        index = *game.script_view->synced_script;
    }

    return index;
}
} // namespace

void import_script_package(core::state &game, const std::string &path) {
    if (game.data == nullptr || game.tasks == nullptr ||
        game.script_package != nullptr) {
        return;
    }

    auto job = std::make_unique<script_package_job>();
    job->importing = true;

    script_package_job *raw = job.get();
    data::store *store = game.data.get();
    raw->path = path;
    game.script_package = std::move(job);
    game.package_busy = true;

    const bool submitted = game.tasks->submit({
        .work =
            [raw, store] {
                try {
                    const script::package_result result =
                        script::stage_script_import(
                            *store, raw->path, raw->document, raw->imported_id);

                    raw->ok = result.ok;
                    raw->error = result.error;
                } catch (const std::exception &) {
                    raw->ok = false;

                    raw->error = std::string(engine::i18n::tr(
                        engine::i18n::key::scriptErrorInvalidPackage));
                }

                raw->finished.store(true, std::memory_order_release);
            },
        .discard = [] {},
    });

    if (!submitted) {
        game.script_package.reset();
        game.package_busy = false;

        show_script_message(game, std::string(engine::i18n::tr(
                                      engine::i18n::key::errImportFailed)));
    }
}

void export_script_package(core::state &game, const std::string &path) {
    if (game.data == nullptr || game.tasks == nullptr ||
        game.script_package != nullptr) {
        return;
    }

    const std::size_t index = export_script_index(game);

    if (index >= game.data->scripts().size()) {
        show_script_message(game, std::string(engine::i18n::tr(
                                      engine::i18n::key::scriptNoSelection)));

        return;
    }

    auto job = std::make_unique<script_package_job>();
    job->importing = false;

    script_package_job *raw = job.get();
    const data::store *store = game.data.get();
    raw->path = path;
    raw->document = game.data->scripts().at(index);
    game.script_package = std::move(job);
    game.package_export_busy = true;

    const bool submitted = game.tasks->submit({
        .work =
            [raw, store] {
                try {
                    const script::package_result result =
                        script::export_script(*store, raw->document, raw->path);

                    raw->ok = result.ok;
                    raw->error = result.error;
                } catch (const std::exception &) {
                    raw->ok = false;

                    raw->error = std::string(
                        engine::i18n::tr(engine::i18n::key::scriptErrorSave));
                }

                raw->finished.store(true, std::memory_order_release);
            },
        .discard = [] {},
    });

    if (!submitted) {
        game.script_package.reset();
        game.package_export_busy = false;

        show_script_message(game, std::string(engine::i18n::tr(
                                      engine::i18n::key::errSaveFailed)));
    }
}

void poll_script_package(core::state &game) {
    script_package_job *job = game.script_package.get();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    const bool importing = job->importing;
    const bool ok = job->ok;
    std::string error = std::move(job->error);
    std::string imported_id = std::move(job->imported_id);
    data::script_document document = std::move(job->document);

    game.script_package.reset();
    game.package_busy = false;
    game.package_export_busy = false;

    if (importing) {
        if (!ok) {
            if (error.empty()) {
                error = std::string(engine::i18n::tr(
                    engine::i18n::key::scriptErrorInvalidPackage));
            }

            show_script_message(game, std::move(error));
            return;
        }

        // The worker wrote the files only, so the store changes on this thread.
        game.data->scripts().push_back(std::move(document));

        const auto found = std::ranges::find(game.data->scripts(), imported_id,
                                             &data::script_document::id);

        if (found != game.data->scripts().end()) {
            game.script_editor.script_index =
                static_cast<std::size_t>(found - game.data->scripts().begin());
        }

        show_script_message(game, std::string(engine::i18n::tr(
                                      engine::i18n::key::scriptImportOk)));

        return;
    }

    if (!ok) {
        ui::pump_file_failures(game);

        if (!game.error_open) {
            if (error.empty()) {
                error = std::string(
                    engine::i18n::tr(engine::i18n::key::scriptErrorSave));
            }

            show_script_message(game, std::move(error));
        }

        return;
    }

    show_script_message(
        game, std::string(engine::i18n::tr(engine::i18n::key::scriptExportOk)));
}
} // namespace manotete::game::core
