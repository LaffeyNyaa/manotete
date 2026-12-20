#include "manotete/game/data/package.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/error_report.h"

namespace manotete::game::core {
namespace {
/// Which package job owns the shared busy flags, so the two state fields the
/// UI reads can never drift apart.
enum class package_job_kind : std::uint8_t { None, Import, Export };

void set_package_busy(core::state &game, package_job_kind kind) {
    game.package_busy = kind != package_job_kind::None;
    game.package_export_busy = kind == package_job_kind::Export;
}

/// The entity one export packages, copied once before the worker starts so
/// the worker never reads the store while the main thread edits it.
struct export_snapshot {
    bool is_map = false;
    data::map map_data;
    data::character character_data;
};

std::string sanitize_component(const std::string &value) {
    std::string result;
    result.reserve(value.size());

    std::ranges::transform(value, std::back_inserter(result), [](char ch) {
        const auto byte = static_cast<unsigned char>(ch);

        const bool unsafe = ch == '<' || ch == '>' || ch == ':' || ch == '"' ||
                            ch == '/' || ch == '\\' || ch == '|' || ch == '?' ||
                            ch == '*' || byte < 0x20;

        return unsafe ? '_' : ch;
    });

    while (!result.empty() && (result.back() == '.' || result.back() == ' ')) {
        result.pop_back();
    }

    return result;
}

void show_package_message(core::state &game, std::string message,
                          core::package_modal modal) {
    game.package_message = std::move(message);
    game.package_modal_active = modal;
}

void show_export_result(core::state &game, std::string message) {
    if (game.current_screen == screen::MapEdit) {
        editor::set_message(game.map_editor.message.data(), message);
    } else if (game.current_screen == screen::CharacterEdit) {
        editor::set_message(game.character_editor.message.data(), message);
    }

    show_package_message(game, std::move(message),
                         core::package_modal::Message);
}

bool package_id_exists(const core::state &game, const std::string &id,
                       bool is_map) {
    if (is_map) {
        return std::ranges::find(game.data->maps(), id, &data::map::id) !=
               game.data->maps().end();
    }

    return std::ranges::find(game.data->characters(), id,
                             &data::character::id) !=
           game.data->characters().end();
}

void submit_package_probe(core::state &game) {
    core::package_import_job *raw = game.package_job.get();
    raw->finished.store(false, std::memory_order_release);
    raw->stage = core::package_stage::Probe;
    set_package_busy(game, package_job_kind::Import);

    const bool submitted = game.tasks->submit({
        .work =
            [raw] {
                try {
                    const data::package_probe_result result =
                        data::probe_package(raw->path);

                    raw->probe_ok = result.ok;
                    raw->probe_error = result.error;
                    raw->id = result.info.id;
                    raw->name = result.info.name;

                    raw->probe_is_map =
                        result.info.kind == data::package_kind::Map;
                } catch (const std::exception &) {
                    raw->probe_ok = false;

                    raw->probe_error = std::string(engine::i18n::tr(
                        engine::i18n::key::packageErrorFormat));
                }

                raw->finished.store(true, std::memory_order_release);
            },
        .discard = [] {},
    });

    if (!submitted) {
        set_package_busy(game, package_job_kind::None);
        game.package_job.reset();

        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::errImportFailed)),
            core::package_modal::Import);
    }
}

void submit_package_import(core::state &game) {
    core::package_import_job *raw = game.package_job.get();
    data::store *store = game.data.get();
    const bool is_map = raw->kind == dialog_kind::MapImport;
    const bool overwrite = raw->overwrite_approved;
    raw->finished.store(false, std::memory_order_release);
    raw->stage = core::package_stage::Import;
    set_package_busy(game, package_job_kind::Import);

    const bool submitted = game.tasks->submit({
        .work =
            [raw, store, is_map, overwrite] {
                try {
                    const data::package_result result =
                        is_map ? data::import_map(*store, raw->path, overwrite,
                                                  raw->imported_id)
                               : data::import_character(*store, raw->path,
                                                        overwrite,
                                                        raw->imported_id);

                    raw->import_ok = result.ok;
                    raw->import_error = result.error;
                } catch (const std::exception &) {
                    raw->import_ok = false;

                    raw->import_error = std::string(engine::i18n::tr(
                        engine::i18n::key::packageErrorImport));
                }

                raw->finished.store(true, std::memory_order_release);
            },
        .discard = [] {},
    });

    if (!submitted) {
        set_package_busy(game, package_job_kind::None);
        game.package_job.reset();

        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::errImportFailed)),
            core::package_modal::Import);
    }
}

void invalidate_package_assets(core::state &game, bool is_map,
                               std::size_t index) {
    if (is_map) {
        if (index >= game.data->maps().size()) {
            return;
        }

        const data::map &entry = game.data->maps().at(index);

        if (!entry.thumbnail.empty()) {
            game.assets->invalidate(game.data->path(entry.thumbnail));
        }

        for (const data::scene &scene : entry.scenes) {
            if (!scene.image.empty()) {
                game.assets->invalidate(game.data->path(scene.image));
            }
        }

        return;
    }

    if (index >= game.data->characters().size()) {
        return;
    }

    const data::character &entry = game.data->characters().at(index);

    for (const data::expression &item : entry.expressions) {
        if (!item.sprite.empty()) {
            game.assets->invalidate(game.data->path(item.sprite));
        }
    }
}

/// Handles the probe worker's result: a failure ends the job, a same-id clash
/// without approval opens the overwrite dialog, and success queues the import.
void poll_probe_stage(core::state &game, core::package_import_job &job,
                      bool is_map) {
    set_package_busy(game, package_job_kind::None);

    if (!job.probe_ok) {
        std::string error = job.probe_error.empty()
                                ? std::string(engine::i18n::tr(
                                      engine::i18n::key::packageErrorFormat))
                                : std::move(job.probe_error);

        show_package_message(game, std::move(error),
                             core::package_modal::Import);

        job.stage = core::package_stage::Done;
        return;
    }

    if (job.probe_is_map != is_map) {
        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorType)),
            core::package_modal::Import);

        job.stage = core::package_stage::Done;
        return;
    }

    const bool name_clash =
        is_map ? game.data->map_name_taken(job.name, job.id)
               : game.data->character_name_taken(job.name, job.id);

    if (name_clash) {
        const std::string_view key =
            is_map ? engine::i18n::key::errNameDuplicateMap
                   : engine::i18n::key::errNameDuplicateCharacter;

        show_package_message(game, engine::i18n::format(key, job.name.c_str()),
                             core::package_modal::Import);

        job.stage = core::package_stage::Done;
        return;
    }

    if (package_id_exists(game, job.id, is_map) && !job.overwrite_approved) {
        const std::string_view key =
            is_map ? engine::i18n::key::dialogOverwriteMap
                   : engine::i18n::key::dialogOverwriteCharacter;

        game.package_overwrite_text =
            engine::i18n::format(key, job.name.c_str());

        game.package_modal_active = core::package_modal::Overwrite;
        job.stage = core::package_stage::Decision;
        return;
    }

    submit_package_import(game);
}

/// Handles the import worker's result, reloading the library entry it wrote.
void poll_import_stage(core::state &game, core::package_import_job &job,
                       bool is_map) {
    set_package_busy(game, package_job_kind::None);

    if (!job.import_ok) {
        std::string error = job.import_error.empty()
                                ? std::string(engine::i18n::tr(
                                      engine::i18n::key::packageErrorImport))
                                : std::move(job.import_error);

        show_package_message(game, std::move(error),
                             core::package_modal::Import);

        job.stage = core::package_stage::Done;
        return;
    }

    const std::optional<std::size_t> index =
        is_map ? game.data->map_reload(job.imported_id)
               : game.data->character_reload(job.imported_id);

    if (!index) {
        show_package_message(game,
                             std::string(engine::i18n::tr(
                                 engine::i18n::key::packageErrorImport)),
                             core::package_modal::Import);
    } else {
        invalidate_package_assets(game, is_map, *index);
        ++game.package_revision;

        show_package_message(
            game,
            std::string(engine::i18n::tr(engine::i18n::key::packageImportOk)),
            core::package_modal::Import);
    }

    job.stage = core::package_stage::Done;
}

void do_poll_package(core::state &game) {
    core::package_import_job *job = game.package_job.get();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    game.tasks->poll();
    job->finished.store(false, std::memory_order_release);

    const bool is_map = job->kind == dialog_kind::MapImport;

    if (job->stage == core::package_stage::Probe) {
        poll_probe_stage(game, *job, is_map);
        return;
    }

    if (job->stage == core::package_stage::Import) {
        poll_import_stage(game, *job, is_map);
    }
}

void do_package_import(core::state &game, const std::string &path,
                       dialog_kind kind) {
    if (game.package_busy || game.package_job != nullptr ||
        game.import_job != nullptr) {
        return;
    }

    auto job = std::make_unique<core::package_import_job>();
    job->kind = kind;
    job->path = path;
    job->stage = core::package_stage::Probe;
    game.package_job = std::move(job);
    submit_package_probe(game);
}

void show_package_save_error(core::state &game) {
    ui::pump_file_failures(game);

    if (game.error_open) {
        return;
    }

    show_export_result(game, std::string(engine::i18n::tr(
                                 engine::i18n::key::packageErrorSave)));
}

void do_poll_package_export(core::state &game) {
    core::package_export_job *job = game.package_export.get();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    game.tasks->poll();
    set_package_busy(game, package_job_kind::None);

    const bool ok = job->ok;
    std::string error = std::move(job->error);
    game.package_export.reset();

    if (ok) {
        show_export_result(game, std::string(engine::i18n::tr(
                                     engine::i18n::key::packageExportOk)));

        return;
    }

    ui::pump_file_failures(game);

    if (game.error_open) {
        return;
    }

    if (error.empty()) {
        error =
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorSave));
    }

    show_export_result(game, std::move(error));
}

/// Saves the edited entity and copies it for the worker; null when the editor
/// holds no entity of the requested kind or the save throws.
std::shared_ptr<const export_snapshot>
capture_export_snapshot(core::state &game, bool is_map) {
    auto snapshot = std::make_shared<export_snapshot>();
    snapshot->is_map = is_map;

    if (is_map) {
        data::map *map_data = editor::current_map(game);

        if (map_data == nullptr) {
            return nullptr;
        }

        std::ignore = game.data->map_save(*map_data);
        snapshot->map_data = *map_data;
        return snapshot;
    }

    data::character *character_data = editor::current_character(game);

    if (character_data == nullptr) {
        return nullptr;
    }

    std::ignore = game.data->character_save(*character_data);
    snapshot->character_data = *character_data;
    return snapshot;
}

/// Builds the chosen destination path, adding the package extension unless
/// the path is a content URI or already carries it.
std::string export_target_path(const std::string &path, bool is_map) {
    const std::string_view extension = is_map
                                           ? data::map_package_extension
                                           : data::character_package_extension;

    std::string target = path;

    if (!engine::platform::file::is_content_uri(path) &&
        !engine::platform::file::has_extension(target, extension)) {
        target += extension;
    }

    return target;
}

void do_package_export(core::state &game, const std::string &path,
                       dialog_kind kind) {
    if (game.package_busy) {
        return;
    }

    const bool is_map = kind == dialog_kind::MapExport;

    std::shared_ptr<const export_snapshot> snapshot;

    try {
        snapshot = capture_export_snapshot(game, is_map);
    } catch (const std::exception &) {
        snapshot.reset();
    }

    if (snapshot == nullptr) {
        show_package_save_error(game);
        return;
    }

    auto job = std::make_unique<core::package_export_job>();
    job->kind = kind;
    job->path = export_target_path(path, is_map);

    core::package_export_job *raw = job.get();
    data::store *store = game.data.get();
    game.package_export = std::move(job);
    set_package_busy(game, package_job_kind::Export);
    raw->finished.store(false, std::memory_order_release);

    const bool submitted = game.tasks->submit({
        .work =
            [raw, store, snapshot] {
                try {
                    const data::package_result result =
                        snapshot->is_map
                            ? data::export_map(*store, snapshot->map_data,
                                               raw->path)
                            : data::export_character(
                                  *store, snapshot->character_data, raw->path);

                    raw->ok = result.ok;
                    raw->error = result.error;
                } catch (const std::exception &) {
                    raw->ok = false;

                    raw->error = std::string(
                        engine::i18n::tr(engine::i18n::key::packageErrorSave));
                }

                raw->finished.store(true, std::memory_order_release);
            },
        .discard = [] {},
    });

    if (!submitted) {
        set_package_busy(game, package_job_kind::None);
        game.package_export.reset();

        show_export_result(game, std::string(engine::i18n::tr(
                                     engine::i18n::key::packageErrorSave)));
    }
}
} // namespace

void close_package_modal(core::state &game) {
    const core::package_modal modal = game.package_modal_active;
    game.package_modal_active = core::package_modal::None;

    if (modal == core::package_modal::Overwrite ||
        (game.package_job != nullptr &&
         game.package_job->stage == core::package_stage::Done)) {
        game.package_job.reset();
    }
}

void confirm_package_overwrite(core::state &game) {
    if (game.package_job == nullptr ||
        game.package_job->stage != core::package_stage::Decision) {
        game.package_modal_active = core::package_modal::None;
        return;
    }

    game.package_job->overwrite_approved = true;
    game.package_modal_active = core::package_modal::None;
    submit_package_import(game);
}

std::string package_export_filename(const std::string &name,
                                    const std::string &id,
                                    std::string_view extension) {
    std::string base = sanitize_component(name);

    if (base.empty()) {
        base = sanitize_component(id);
    }

    if (!engine::platform::file::has_extension(base, extension)) {
        base += extension;
    }

    return base;
}

void start_package_import(state &game, const std::string &path,
                          dialog_kind kind) {
    do_package_import(game, path, kind);
}

void poll_package_import(state &game) { do_poll_package(game); }

void poll_package_export(state &game) { do_poll_package_export(game); }

void export_package(state &game, const std::string &path, dialog_kind kind) {
    do_package_export(game, path, kind);
}
} // namespace manotete::game::core
