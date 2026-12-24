#ifndef MANOTETE_GAME_CORE_PACKAGE_FLOW_H
#define MANOTETE_GAME_CORE_PACKAGE_FLOW_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "manotete/game/core/dialog_host.h"
#include "manotete/game/data/script.h"

namespace manotete::game::core {
class game;

/// Which package dialog currently blocks the screen.
enum class package_modal : std::uint8_t {
    None = 0,
    Message,
    Import,
    Overwrite,
};

enum class package_stage : std::uint8_t { Probe = 0, Decision, Import, Done };

/// One map or character package import carried out off the main thread.
struct package_import_job {
    package_stage stage = package_stage::Probe;
    dialog_kind kind = dialog_kind::None;
    std::string path;
    std::string id;
    std::string name;
    bool probe_is_map = true;
    bool probe_ok = false;
    std::string probe_error;
    bool overwrite_approved = false;
    bool import_ok = false;
    std::string import_error;
    std::string imported_id;
    std::atomic<bool> finished = false;
};

/// One map or character package export carried out off the main thread.
struct package_export_job {
    dialog_kind kind = dialog_kind::None;
    std::string path;
    bool ok = false;
    std::string error;
    std::atomic<bool> finished = false;
};

/// One script package import or export carried out off the main thread.
/// The import writes files only; the changed screen adds the returned document
/// to the store, because a worker must never touch the store's script list the
/// main thread reads while drawing.
struct script_package_job {
    bool importing = true;
    bool ok = false;
    std::string error;
    std::string imported_id;

    /// The package file the worker reads or writes. The job holds it so the
    /// submitted task captures only pointers: copying a captured string would
    /// allocate inside the pool's non-throwing task wrapper.
    std::string path;

    data::script_document document;
    std::atomic<bool> finished = false;
};

/// Owns map, character and script package jobs and their modal state.
class package_flow {
  public:
    explicit package_flow(game &owner);

    ~package_flow();
    package_flow(const package_flow &) = delete;
    package_flow &operator=(const package_flow &) = delete;
    package_flow(package_flow &&) = delete;
    package_flow &operator=(package_flow &&) = delete;

    /// Closes the active package dialog and cancels a pending import when
    /// needed.
    /// @throws std::bad_alloc when cancelling allocates.
    void close_modal();

    /// Approves an overwrite and submits the pending package import.
    /// @throws std::bad_alloc when submitting the job allocates.
    void confirm_overwrite();

    /// Starts a map or character package import from a chosen path.
    /// @param path Package file selected by the dialog.
    /// @param kind Whether a map or a character package was picked.
    /// @throws std::bad_alloc when creating the job allocates.
    void start_import(const std::string &path, dialog_kind kind);

    /// Collects a finished package probe or import on the main thread.
    /// @throws std::bad_alloc when applying the result allocates.
    void poll_import();

    /// Collects a finished package export on the main thread.
    /// @throws std::bad_alloc when applying the result allocates.
    void poll_export();

    /// Writes a map or character package to the chosen path.
    /// @param path Destination file selected by the dialog.
    /// @param kind Whether a map or a character package is exported.
    /// @throws std::bad_alloc when creating the job allocates.
    void export_package(const std::string &path, dialog_kind kind);

    /// Starts a script package import on the worker pool, so a big package
    /// never freezes the frame it was picked from.
    /// @param path Package file selected by the dialog.
    /// @throws std::bad_alloc when creating the job allocates.
    void import_script_package(const std::string &path);

    /// Starts a script package export on the worker pool.
    /// @param path Destination file selected by the dialog.
    /// @throws std::bad_alloc when creating the job allocates.
    void export_script_package(const std::string &path);

    /// Collects a finished script package job and shows its result.
    /// @throws std::bad_alloc when applying the result allocates.
    void poll_script_package();

    /// Releases worker-owned jobs once the worker pools have been joined.
    /// @throws std::bad_alloc or std::runtime_error on job teardown.
    void shutdown();

    /// Returns the game instance this flow mutates.
    /// @return Owning game instance.
    [[nodiscard]] game &owner() const;

    [[nodiscard]] package_modal active_modal() const;
    void set_active_modal(package_modal value);
    [[nodiscard]] bool busy() const;
    void set_busy(bool value);
    [[nodiscard]] bool export_busy() const;
    void set_export_busy(bool value);
    [[nodiscard]] std::size_t revision() const;
    void set_revision(std::size_t value);
    [[nodiscard]] std::string &message();
    [[nodiscard]] std::string &overwrite_text();
    [[nodiscard]] package_import_job *import_job();
    [[nodiscard]] package_export_job *export_job();
    [[nodiscard]] script_package_job *script_job();
    void set_import_job(std::unique_ptr<package_import_job> job);
    void set_export_job(std::unique_ptr<package_export_job> job);
    void set_script_job(std::unique_ptr<script_package_job> job);
    void reset_import_job();
    void reset_export_job();
    void reset_script_job();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_PACKAGE_FLOW_H
