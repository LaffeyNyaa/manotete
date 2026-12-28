#include "manotete/game/editor/package_worker.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/data/package.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/editor_message_writer.h"

namespace manotete::game::core {
package_worker::package_worker(package_flow *flow, game *owner)
    : flow_(flow), owner_(owner) {}

void package_worker::set_busy(package_job_kind kind) const {
    flow_->set_busy(kind != package_job_kind::None);
    flow_->set_export_busy(kind == package_job_kind::Export);
}

void package_worker::show_message(std::string message,
                                  package_modal modal) const {
    flow_->message() = std::move(message);
    flow_->set_active_modal(modal);
}

void package_worker::show_export_result(std::string message) const {
    if (owner_->screens().current_screen() == screen::MapEdit) {
        editor::editor_message_writer{owner_->map_editor().message}.set(
            message);
    } else if (owner_->screens().current_screen() == screen::CharacterEdit) {
        editor::editor_message_writer{owner_->character_editor().message}.set(
            message);
    }

    show_message(std::move(message), package_modal::Message);
}

bool package_worker::package_id_exists(const std::string &id,
                                       bool is_map) const {
    if (is_map) {
        return std::ranges::find(owner_->data()->maps(), id, &data::map::id) !=
               owner_->data()->maps().end();
    }

    return std::ranges::find(owner_->data()->characters(), id,
                             &data::character::id) !=
           owner_->data()->characters().end();
}

void package_worker::submit_probe() const {
    package_import_job *raw = flow_->import_job();
    raw->finished.store(false, std::memory_order_release);
    raw->stage = package_stage::Probe;
    set_busy(package_job_kind::Import);

    const bool submitted = owner_->tasks()->submit({
        .work =
            [raw] {
                try {
                    const data::package_probe_result result =
                        data::package_ops::probe_package(raw->path);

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
        set_busy(package_job_kind::None);
        flow_->reset_import_job();

        show_message(
            std::string(engine::i18n::tr(engine::i18n::key::errImportFailed)),
            package_modal::Import);
    }
}

void package_worker::submit_import() const {
    package_import_job *raw = flow_->import_job();
    data::store *store = owner_->data();
    const bool is_map = raw->kind == dialog_kind::MapImport;
    const bool overwrite = raw->overwrite_approved;
    raw->finished.store(false, std::memory_order_release);
    raw->stage = package_stage::Import;
    set_busy(package_job_kind::Import);

    const bool submitted = owner_->tasks()->submit({
        .work =
            [raw, store, is_map, overwrite] {
                try {
                    const data::package_result result =
                        is_map
                            ? data::package_ops::import_map(*store, raw->path,
                                                            overwrite,
                                                            raw->imported_id)
                            : data::package_ops::import_character(
                                  *store, raw->path, overwrite,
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
        set_busy(package_job_kind::None);
        flow_->reset_import_job();

        show_message(
            std::string(engine::i18n::tr(engine::i18n::key::errImportFailed)),
            package_modal::Import);
    }
}

void package_worker::invalidate_assets(bool is_map, std::size_t index) const {
    if (is_map) {
        if (index >= owner_->data()->maps().size()) {
            return;
        }

        const data::map &entry = owner_->data()->maps().at(index);

        if (!entry.thumbnail.empty()) {
            owner_->assets()->invalidate(owner_->data()->path(entry.thumbnail));
        }

        for (const data::scene &scene : entry.scenes) {
            if (!scene.image.empty()) {
                owner_->assets()->invalidate(owner_->data()->path(scene.image));
            }
        }

        return;
    }

    if (index >= owner_->data()->characters().size()) {
        return;
    }

    const data::character &entry = owner_->data()->characters().at(index);

    for (const data::expression &item : entry.expressions) {
        if (!item.sprite.empty()) {
            owner_->assets()->invalidate(owner_->data()->path(item.sprite));
        }
    }
}

std::string package_worker::export_target_path(const std::string &path,
                                               bool is_map) {
    const std::string_view extension = is_map
                                           ? data::map_package_extension
                                           : data::character_package_extension;

    std::string target = path;

    if (!engine::platform::file::file_io::is_content_uri(path) &&
        !engine::platform::file::has_extension(target, extension)) {
        target += extension;
    }

    return target;
}

void package_worker::poll_probe_stage(package_import_job &job,
                                      bool is_map) const {
    set_busy(package_job_kind::None);

    if (!job.probe_ok) {
        std::string error = job.probe_error.empty()
                                ? std::string(engine::i18n::tr(
                                      engine::i18n::key::packageErrorFormat))
                                : std::move(job.probe_error);

        show_message(std::move(error), package_modal::Import);
        job.stage = package_stage::Done;
        return;
    }

    if (job.probe_is_map != is_map) {
        show_message(
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorType)),
            package_modal::Import);

        job.stage = package_stage::Done;
        return;
    }

    const bool name_clash =
        is_map ? owner_->data()->map_name_taken(job.name, job.id)
               : owner_->data()->character_name_taken(job.name, job.id);

    if (name_clash) {
        const std::string_view key =
            is_map ? engine::i18n::key::errNameDuplicateMap
                   : engine::i18n::key::errNameDuplicateCharacter;

        show_message(engine::i18n::format(key, job.name.c_str()),
                     package_modal::Import);

        job.stage = package_stage::Done;
        return;
    }

    if (package_id_exists(job.id, is_map) && !job.overwrite_approved) {
        const std::string_view key =
            is_map ? engine::i18n::key::dialogOverwriteMap
                   : engine::i18n::key::dialogOverwriteCharacter;

        flow_->overwrite_text() = engine::i18n::format(key, job.name.c_str());

        flow_->set_active_modal(package_modal::Overwrite);
        job.stage = package_stage::Decision;
        return;
    }

    submit_import();
}

void package_worker::poll_import_stage(package_import_job &job,
                                       bool is_map) const {
    set_busy(package_job_kind::None);

    if (!job.import_ok) {
        std::string error = job.import_error.empty()
                                ? std::string(engine::i18n::tr(
                                      engine::i18n::key::packageErrorImport))
                                : std::move(job.import_error);

        show_message(std::move(error), package_modal::Import);
        job.stage = package_stage::Done;
        return;
    }

    const std::optional<std::size_t> index =
        is_map ? owner_->data()->map_reload(job.imported_id)
               : owner_->data()->character_reload(job.imported_id);

    if (!index) {
        show_message(std::string(engine::i18n::tr(
                         engine::i18n::key::packageErrorImport)),
                     package_modal::Import);
    } else {
        invalidate_assets(is_map, *index);
        flow_->set_revision(flow_->revision() + 1);

        show_message(
            std::string(engine::i18n::tr(engine::i18n::key::packageImportOk)),
            package_modal::Import);
    }

    job.stage = package_stage::Done;
}

void package_worker::poll_import() const {
    package_import_job *job = flow_->import_job();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    owner_->tasks()->poll();
    job->finished.store(false, std::memory_order_release);

    const bool is_map = job->kind == dialog_kind::MapImport;

    if (job->stage == package_stage::Probe) {
        poll_probe_stage(*job, is_map);
        return;
    }

    if (job->stage == package_stage::Import) {
        poll_import_stage(*job, is_map);
    }
}

void package_worker::start_import(const std::string &path,
                                  dialog_kind kind) const {
    if (flow_->busy() || flow_->import_job() != nullptr ||
        owner_->import_job() != nullptr) {
        return;
    }

    auto job = std::make_unique<package_import_job>();
    job->kind = kind;
    job->path = path;
    job->stage = package_stage::Probe;
    flow_->set_import_job(std::move(job));
    submit_probe();
}

void package_worker::show_package_save_error() const {
    owner_->dialogs().pump_file_failures();

    if (owner_->dialogs().error_open()) {
        return;
    }

    show_export_result(
        std::string(engine::i18n::tr(engine::i18n::key::packageErrorSave)));
}

void package_worker::poll_export() const {
    package_export_job *job = flow_->export_job();

    if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
        return;
    }

    owner_->tasks()->poll();
    set_busy(package_job_kind::None);

    const bool ok = job->ok;
    std::string error = std::move(job->error);
    flow_->reset_export_job();

    if (ok) {
        show_export_result(
            std::string(engine::i18n::tr(engine::i18n::key::packageExportOk)));

        return;
    }

    owner_->dialogs().pump_file_failures();

    if (owner_->dialogs().error_open()) {
        return;
    }

    if (error.empty()) {
        error =
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorSave));
    }

    show_export_result(std::move(error));
}

std::shared_ptr<const package_worker::export_snapshot>
package_worker::capture_export_snapshot(bool is_map) const {
    auto snapshot = std::make_shared<export_snapshot>();
    snapshot->is_map = is_map;

    if (is_map) {
        data::map *map_data = owner_->current_map();

        if (map_data == nullptr) {
            return nullptr;
        }

        std::ignore = owner_->data()->map_save(*map_data);
        snapshot->map_data = *map_data;
        return snapshot;
    }

    data::character *character_data = owner_->current_character();

    if (character_data == nullptr) {
        return nullptr;
    }

    std::ignore = owner_->data()->character_save(*character_data);
    snapshot->character_data = *character_data;
    return snapshot;
}

void package_worker::export_package(const std::string &path,
                                    dialog_kind kind) const {
    if (flow_->busy()) {
        return;
    }

    const bool is_map = kind == dialog_kind::MapExport;

    std::shared_ptr<const export_snapshot> snapshot;

    try {
        snapshot = capture_export_snapshot(is_map);
    } catch (const std::exception &) {
        snapshot.reset();
    }

    if (snapshot == nullptr) {
        show_package_save_error();
        return;
    }

    auto job = std::make_unique<package_export_job>();
    job->kind = kind;
    job->path = export_target_path(path, is_map);

    package_export_job *raw = job.get();
    data::store *store = owner_->data();
    flow_->set_export_job(std::move(job));
    set_busy(package_job_kind::Export);
    raw->finished.store(false, std::memory_order_release);

    const bool submitted = owner_->tasks()->submit({
        .work =
            [raw, store, snapshot] {
                try {
                    const data::package_result result =
                        snapshot->is_map
                            ? data::package_ops::export_map(
                                  *store, snapshot->map_data, raw->path)
                            : data::package_ops::export_character(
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
        set_busy(package_job_kind::None);
        flow_->reset_export_job();

        show_export_result(
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorSave)));
    }
}

void package_worker::close_modal() const {
    const package_modal modal = flow_->active_modal();
    flow_->set_active_modal(package_modal::None);

    package_import_job *job = flow_->import_job();

    if (modal == package_modal::Overwrite ||
        (job != nullptr && job->stage == package_stage::Done)) {
        flow_->reset_import_job();
    }
}

void package_worker::confirm_overwrite() const {
    package_import_job *job = flow_->import_job();

    if (job == nullptr || job->stage != package_stage::Decision) {
        flow_->set_active_modal(package_modal::None);
        return;
    }

    job->overwrite_approved = true;
    flow_->set_active_modal(package_modal::None);
    submit_import();
}
} // namespace manotete::game::core
