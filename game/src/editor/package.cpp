#include "manotete/game/data/package.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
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
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/editor/editor.h"

namespace manotete::game::core {
namespace {
/// Which package job owns the shared busy flags, so the two state fields the
/// UI reads can never drift apart.
enum class package_job_kind : std::uint8_t { None, Import, Export };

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

/// Builds the chosen destination path, adding the package extension unless
/// the path is a content URI or already carries it.
/// @param path Game-form path using forward slashes.
/// @param is_map True when the target entity is a map rather than a script.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc or std::exception when allocating or when file, JSON
/// or engine operations
///         fail.
std::string export_target_path(const std::string &path, bool is_map) {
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

struct package_flow_worker {
    package_flow *flow;
    game *owner;

    void set_busy(package_job_kind kind) const {
        flow->set_busy(kind != package_job_kind::None);
        flow->set_export_busy(kind == package_job_kind::Export);
    }

    void show_message(std::string message, package_modal modal) const {
        flow->message() = std::move(message);
        flow->set_active_modal(modal);
    }

    void show_export_result(std::string message) const {
        if (owner->screens().current_screen() == screen::MapEdit) {
            editor::set_message(owner->map_editor().message.data(), message);
        } else if (owner->screens().current_screen() == screen::CharacterEdit) {
            editor::set_message(owner->character_editor().message.data(),
                                message);
        }

        show_message(std::move(message), package_modal::Message);
    }

    [[nodiscard]] bool package_id_exists(const std::string &id,
                                         bool is_map) const {
        if (is_map) {
            return std::ranges::find(owner->data()->maps(), id,
                                     &data::map::id) !=
                   owner->data()->maps().end();
        }

        return std::ranges::find(owner->data()->characters(), id,
                                 &data::character::id) !=
               owner->data()->characters().end();
    }

    void submit_probe() const {
        package_import_job *raw = flow->import_job();
        raw->finished.store(false, std::memory_order_release);
        raw->stage = package_stage::Probe;
        set_busy(package_job_kind::Import);

        const bool submitted = owner->tasks()->submit({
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
            flow->reset_import_job();

            show_message(std::string(engine::i18n::tr(
                             engine::i18n::key::errImportFailed)),
                         package_modal::Import);
        }
    }

    void submit_import() const {
        package_import_job *raw = flow->import_job();
        data::store *store = owner->data();
        const bool is_map = raw->kind == dialog_kind::MapImport;
        const bool overwrite = raw->overwrite_approved;
        raw->finished.store(false, std::memory_order_release);
        raw->stage = package_stage::Import;
        set_busy(package_job_kind::Import);

        const bool submitted = owner->tasks()->submit({
            .work =
                [raw, store, is_map, overwrite] {
                    try {
                        const data::package_result result =
                            is_map ? data::package_ops::import_map(
                                         *store, raw->path, overwrite,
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
            flow->reset_import_job();

            show_message(std::string(engine::i18n::tr(
                             engine::i18n::key::errImportFailed)),
                         package_modal::Import);
        }
    }

    void invalidate_assets(bool is_map, std::size_t index) const {
        if (is_map) {
            if (index >= owner->data()->maps().size()) {
                return;
            }

            const data::map &entry = owner->data()->maps().at(index);

            if (!entry.thumbnail.empty()) {
                owner->assets()->invalidate(
                    owner->data()->path(entry.thumbnail));
            }

            for (const data::scene &scene : entry.scenes) {
                if (!scene.image.empty()) {
                    owner->assets()->invalidate(
                        owner->data()->path(scene.image));
                }
            }

            return;
        }

        if (index >= owner->data()->characters().size()) {
            return;
        }

        const data::character &entry = owner->data()->characters().at(index);

        for (const data::expression &item : entry.expressions) {
            if (!item.sprite.empty()) {
                owner->assets()->invalidate(owner->data()->path(item.sprite));
            }
        }
    }

    /// Handles the probe worker's result: a failure ends the job, a same-id
    /// clash without approval opens the overwrite dialog, and success queues
    /// the import.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @throws std::bad_alloc when allocating state or buffers.
    void poll_probe_stage(package_import_job &job, bool is_map) const {
        set_busy(package_job_kind::None);

        if (!job.probe_ok) {
            std::string error =
                job.probe_error.empty()
                    ? std::string(engine::i18n::tr(
                          engine::i18n::key::packageErrorFormat))
                    : std::move(job.probe_error);

            show_message(std::move(error), package_modal::Import);
            job.stage = package_stage::Done;
            return;
        }

        if (job.probe_is_map != is_map) {
            show_message(std::string(engine::i18n::tr(
                             engine::i18n::key::packageErrorType)),
                         package_modal::Import);

            job.stage = package_stage::Done;
            return;
        }

        const bool name_clash =
            is_map ? owner->data()->map_name_taken(job.name, job.id)
                   : owner->data()->character_name_taken(job.name, job.id);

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

            flow->overwrite_text() =
                engine::i18n::format(key, job.name.c_str());

            flow->set_active_modal(package_modal::Overwrite);
            job.stage = package_stage::Decision;
            return;
        }

        submit_import();
    }

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @throws std::bad_alloc when allocating state or buffers.
    void poll_import_stage(package_import_job &job, bool is_map) const {
        set_busy(package_job_kind::None);

        if (!job.import_ok) {
            std::string error =
                job.import_error.empty()
                    ? std::string(engine::i18n::tr(
                          engine::i18n::key::packageErrorImport))
                    : std::move(job.import_error);

            show_message(std::move(error), package_modal::Import);
            job.stage = package_stage::Done;
            return;
        }

        const std::optional<std::size_t> index =
            is_map ? owner->data()->map_reload(job.imported_id)
                   : owner->data()->character_reload(job.imported_id);

        if (!index) {
            show_message(std::string(engine::i18n::tr(
                             engine::i18n::key::packageErrorImport)),
                         package_modal::Import);
        } else {
            invalidate_assets(is_map, *index);
            flow->set_revision(flow->revision() + 1);

            show_message(std::string(engine::i18n::tr(
                             engine::i18n::key::packageImportOk)),
                         package_modal::Import);
        }

        job.stage = package_stage::Done;
    }

    void poll_import() const {
        package_import_job *job = flow->import_job();

        if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
            return;
        }

        owner->tasks()->poll();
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

    void start_import(const std::string &path, dialog_kind kind) const {
        if (flow->busy() || flow->import_job() != nullptr ||
            owner->import_job() != nullptr) {
            return;
        }

        auto job = std::make_unique<package_import_job>();
        job->kind = kind;
        job->path = path;
        job->stage = package_stage::Probe;
        flow->set_import_job(std::move(job));
        submit_probe();
    }

    void show_package_save_error() const {
        owner->dialogs().pump_file_failures();

        if (owner->dialogs().error_open()) {
            return;
        }

        show_export_result(
            std::string(engine::i18n::tr(engine::i18n::key::packageErrorSave)));
    }

    void poll_export() const {
        package_export_job *job = flow->export_job();

        if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
            return;
        }

        owner->tasks()->poll();
        set_busy(package_job_kind::None);

        const bool ok = job->ok;
        std::string error = std::move(job->error);
        flow->reset_export_job();

        if (ok) {
            show_export_result(std::string(
                engine::i18n::tr(engine::i18n::key::packageExportOk)));

            return;
        }

        owner->dialogs().pump_file_failures();

        if (owner->dialogs().error_open()) {
            return;
        }

        if (error.empty()) {
            error = std::string(
                engine::i18n::tr(engine::i18n::key::packageErrorSave));
        }

        show_export_result(std::move(error));
    }

    /// Saves the edited entity and copies it for the worker; null when the
    /// editor holds no entity of the requested kind or the save throws.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] std::shared_ptr<const export_snapshot>
    capture_export_snapshot(bool is_map) const {
        auto snapshot = std::make_shared<export_snapshot>();
        snapshot->is_map = is_map;

        if (is_map) {
            data::map *map_data = owner->current_map();

            if (map_data == nullptr) {
                return nullptr;
            }

            std::ignore = owner->data()->map_save(*map_data);
            snapshot->map_data = *map_data;
            return snapshot;
        }

        data::character *character_data = owner->current_character();

        if (character_data == nullptr) {
            return nullptr;
        }

        std::ignore = owner->data()->character_save(*character_data);
        snapshot->character_data = *character_data;
        return snapshot;
    }

    void do_export(const std::string &path, dialog_kind kind) const {
        if (flow->busy()) {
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
        data::store *store = owner->data();
        flow->set_export_job(std::move(job));
        set_busy(package_job_kind::Export);
        raw->finished.store(false, std::memory_order_release);

        const bool submitted = owner->tasks()->submit({
            .work =
                [raw, store, snapshot] {
                    try {
                        const data::package_result result =
                            snapshot->is_map
                                ? data::package_ops::export_map(
                                      *store, snapshot->map_data, raw->path)
                                : data::package_ops::export_character(
                                      *store, snapshot->character_data,
                                      raw->path);

                        raw->ok = result.ok;
                        raw->error = result.error;
                    } catch (const std::exception &) {
                        raw->ok = false;

                        raw->error = std::string(engine::i18n::tr(
                            engine::i18n::key::packageErrorSave));
                    }

                    raw->finished.store(true, std::memory_order_release);
                },
            .discard = [] {},
        });

        if (!submitted) {
            set_busy(package_job_kind::None);
            flow->reset_export_job();

            show_export_result(std::string(
                engine::i18n::tr(engine::i18n::key::packageErrorSave)));
        }
    }

    void close_modal() const {
        const package_modal modal = flow->active_modal();
        flow->set_active_modal(package_modal::None);

        package_import_job *job = flow->import_job();

        if (modal == package_modal::Overwrite ||
            (job != nullptr && job->stage == package_stage::Done)) {
            flow->reset_import_job();
        }
    }

    void confirm_overwrite() const {
        package_import_job *job = flow->import_job();

        if (job == nullptr || job->stage != package_stage::Decision) {
            flow->set_active_modal(package_modal::None);
            return;
        }

        job->overwrite_approved = true;
        flow->set_active_modal(package_modal::None);
        submit_import();
    }
};
} // namespace

/// Builds a safe package file name from an entity name and id.
/// @param name Display name of the entity.
/// @param id Folder id of the entity.
/// @param extension Package file extension.
/// @return A sanitized file name.
/// @throws std::bad_alloc when building the name allocates.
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

void package_flow::close_modal() {
    package_flow_worker{.flow = this, .owner = &owner()}.close_modal();
}

void package_flow::confirm_overwrite() {
    package_flow_worker{.flow = this, .owner = &owner()}.confirm_overwrite();
}

void package_flow::start_import(const std::string &path, dialog_kind kind) {
    package_flow_worker{.flow = this, .owner = &owner()}.start_import(path,
                                                                      kind);
}

void package_flow::poll_import() {
    package_flow_worker{.flow = this, .owner = &owner()}.poll_import();
}

void package_flow::poll_export() {
    package_flow_worker{.flow = this, .owner = &owner()}.poll_export();
}

void package_flow::export_package(const std::string &path, dialog_kind kind) {
    package_flow_worker{.flow = this, .owner = &owner()}.do_export(path, kind);
}
} // namespace manotete::game::core
