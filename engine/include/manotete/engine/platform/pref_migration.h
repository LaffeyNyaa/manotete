#ifndef MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_H
#define MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_H

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::engine::platform {
/// One directory entry the migration moves out of the nested pre-0.3.3 layout.
struct migration_entry {
    std::string name;
    std::string source;
    std::string destination;
};

/// The sibling `destination` moves aside to when it is already occupied, so
/// the nested entry with the same name can never overwrite anything.
std::string migration_backup_name(std::string_view destination);

/// Flattens the nested directory an old version left inside the user data
/// directory, one entry per `advance`, so a loading screen can draw progress
/// between the moves. Nothing is ever overwritten or deleted: an occupied
/// destination moves aside to a `.migrated-backup` sibling first.
class pref_migration {
  public:
    /// Entries already processed out of the ones planned.
    struct progress {
        std::size_t step = 0;
        std::size_t total = 0;
    };

    /// Plans the moves for the user directory `base` without touching it.
    /// @throws std::bad_alloc when a container or string grows.
    explicit pref_migration(std::string_view base);

    ~pref_migration();
    pref_migration(const pref_migration &) = delete;
    pref_migration &operator=(const pref_migration &) = delete;
    pref_migration(pref_migration &&) = delete;
    pref_migration &operator=(pref_migration &&) = delete;

    [[nodiscard]] bool pending() const;

    /// Moves the next planned entry. An entry whose destination is occupied
    /// has the occupier renamed aside first; one that cannot be moved stays in
    /// the nested directory and the next launch retries it.
    void advance();

    [[nodiscard]] progress status() const;

    /// @return True when this launch had old data to migrate at all.
    [[nodiscard]] bool needed() const;

    /// Emits the localized summary: one INFO line for the moved count and one
    /// WARN per conflict or entry that could not be moved.
    void log_summary() const;

    /// The entries of `nested` and the moves that flatten them into `base`, in
    /// the one sorted order every launch uses. It reads the filesystem only.
    /// @throws std::bad_alloc or std::runtime_error on filesystem or allocation
    /// failure.
    static std::vector<migration_entry> migration_plan(std::string_view base,
                                                       std::string_view nested);

    /// Runs the launch migration over the process user data directory to
    /// completion, silently, before the log file or any data subdirectory
    /// exists.
    /// @throws std::bad_alloc or std::runtime_error on filesystem or allocation
    /// failure.
    static void pref_migration_run();

    /// @return True when this launch had old data to migrate.
    [[nodiscard]] static bool pref_migration_was_needed();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

inline constexpr auto pref_migration_was_needed =
    &pref_migration::pref_migration_was_needed;
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_H
