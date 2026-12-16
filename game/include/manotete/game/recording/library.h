#ifndef MANOTETE_GAME_RECORDING_LIBRARY_H
#define MANOTETE_GAME_RECORDING_LIBRARY_H

#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/recording/manifest.h"

namespace manotete::game::recording {
/** One recording the library lists. */
struct recording_info {
    /** Absolute directory of the recording. */
    std::string directory;

    /** The directory's own name, which is also the display name. */
    std::string name;

    manifest meta;

    /** False when the recording cannot be played; `error` says why. */
    bool playable = true;

    std::string error;
};

/** The outcome of one user-visible library operation. */
struct library_result {
    bool ready = false;
    bool ok = false;

    /** Localized message for a failure; empty on success. */
    std::string message;
};

/** Lists, scans, renames, deletes, imports and exports recordings. Every
    potentially slow operation runs on the given worker pool and is collected
    by `update` on the main thread. */
class library {
  public:
    library(std::string root, engine::core::task_pool &workers);

    ~library();

    library(const library &) = delete;
    library &operator=(const library &) = delete;
    library(library &&) = delete;
    library &operator=(library &&) = delete;

    /** Rescans the recordings root on the worker. */
    void refresh();

    void rename(std::size_t index, const std::string &new_name);
    void remove(std::size_t index);

    /** Installs one `.manoteterecord` archive; `source` may be a content URI.
     */
    void import_package(const std::string &source);

    /** Writes one recording as a `.manoteterecord` archive; `destination` may
       be a content URI. */
    void export_package(std::size_t index, const std::string &destination);

    /** Queues a worker sweep that removes finished recordings shorter than
        three minutes; pass directories that must survive, such as the one the
        menu is playing. */
    void prune_short(std::vector<std::string> protected_directories);

    /** Collects a finished worker operation and updates the entry list. */
    void update();

    [[nodiscard]] bool busy() const;
    [[nodiscard]] bool scanning() const;

    [[nodiscard]] const std::vector<recording_info> &entries() const;

    /** True once after a scan changed the listed recordings. */
    bool consume_changed();

    /** Removes and returns the last completed operation's result. */
    library_result take_result();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_LIBRARY_H
