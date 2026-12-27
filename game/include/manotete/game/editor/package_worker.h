#ifndef MANOTETE_GAME_EDITOR_PACKAGE_WORKER_H
#define MANOTETE_GAME_EDITOR_PACKAGE_WORKER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "manotete/game/core/game.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/map.h"

namespace manotete::game::core {
/// Runs the map, character and script package jobs of one flow: it queues the
/// probe, import and export work on the task pool, collects the finished jobs
/// on the main thread and reports every outcome through the flow's modal.
class package_worker {
  public:
    /// @param flow Flow holding the shared jobs and busy flags.
    /// @param owner Game whose store and editors the jobs touch.
    package_worker(package_flow *flow, game *owner);

    void close_modal() const;
    void confirm_overwrite() const;

    void start_import(const std::string &path, dialog_kind kind) const;
    void poll_import() const;
    void poll_export() const;
    void export_package(const std::string &path, dialog_kind kind) const;

  private:
    /// Which package job owns the shared busy flags, so the two state fields
    /// the UI reads can never drift apart.
    enum class package_job_kind : std::uint8_t { None, Import, Export };

    /// The entity one export packages, copied once before the worker starts so
    /// the worker never reads the store while the main thread edits it.
    struct export_snapshot {
        bool is_map = false;
        data::map map_data;
        data::character character_data;
    };

    void set_busy(package_job_kind kind) const;
    void show_message(std::string message, package_modal modal) const;
    void show_export_result(std::string message) const;

    [[nodiscard]] bool package_id_exists(const std::string &id,
                                         bool is_map) const;

    void submit_probe() const;
    void submit_import() const;
    void invalidate_assets(bool is_map, std::size_t index) const;

    /// Builds the chosen destination path, adding the package extension unless
    /// the path is a content URI or already carries it.
    /// @param path Game-form path using forward slashes.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when the target string grows.
    static std::string export_target_path(const std::string &path, bool is_map);

    /// Handles the probe worker's result: a failure ends the job, a same-id
    /// clash without approval opens the overwrite dialog, and success queues
    /// the import.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @throws std::bad_alloc when allocating state or buffers.
    void poll_probe_stage(package_import_job &job, bool is_map) const;

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @throws std::bad_alloc when allocating state or buffers.
    void poll_import_stage(package_import_job &job, bool is_map) const;

    void show_package_save_error() const;

    /// Saves the edited entity and copies it for the worker; null when the
    /// editor holds no entity of the requested kind or the save throws.
    /// @param is_map True when the target entity is a map rather than a script.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] std::shared_ptr<const export_snapshot>
    capture_export_snapshot(bool is_map) const;

    package_flow *flow_;
    game *owner_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_EDITOR_PACKAGE_WORKER_H
