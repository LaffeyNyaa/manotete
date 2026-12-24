#include "manotete/engine/platform/pref_migration.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

namespace manotete::engine::platform {
namespace {
/// The directory name every version before the single-level pref path kept its
/// data under, inside the new base directory.
constexpr std::string_view legacy_directory = "Manotete";

// `file::rename` logs every failure, and the first log record opens the log
// file in `<base>/logs` while the nested `logs` folder may still be waiting to
// move, which would make that move conflict with the fresh folder forever on
// Windows. The migration therefore renames through SDL directly and defers
// every warning to the summary, which runs once the nested folder is gone.

/// What the launch's migration did; a state class because the loading screen
/// reads the outcome long after the migration object is gone.
struct launch_record {
    static launch_record &instance() {
        static launch_record record;
        return record;
    }

    bool needed = false;
};

/// One destination moved aside and the sibling it now lives under.
struct moved_aside {
    std::string name;
    std::string backup;
};

struct migration_helpers {
    static bool rename_entry(const file::path_pair &paths) {
        // SDL's C path API needs NUL-terminated text, and the pair's views only
        // borrow, so the rename copies each side into an owning buffer.
        const std::string source(paths.source);
        const std::string destination(paths.destination);
        return SDL_RenamePath(source.c_str(), destination.c_str());
    }

    /// The name after the last separator, for warning lines that stay short.
    static std::string final_segment(const std::string &path) {
        const std::size_t separator = path.find_last_of("/\\");

        return separator == std::string::npos ? path
                                              : path.substr(separator + 1);
    }

    /// Whether `path` is occupied by a file or a directory; `file::exists` only
    /// accepts files, and the nested layout holds both.
    static bool path_taken(const std::string &path) {
        return file::file_io::exists(path) || file::file_io::is_directory(path);
    }
};
} // namespace

std::vector<migration_entry>
pref_migration::migration_plan(std::string_view base, std::string_view nested) {
    const std::vector<std::string> names = file::file_io::entries(
        std::string{nested}, "*", file::entry_filter::All);

    std::vector<migration_entry> plan;
    plan.reserve(names.size());

    for (const std::string &name : names) {
        plan.push_back(migration_entry{
            .name = name,
            .source = file::join({.directory = nested, .name = name}),
            .destination = file::join({.directory = base, .name = name}),
        });
    }

    return plan;
}

std::string migration_backup_name(std::string_view destination) {
    std::string backup{destination};
    backup += ".migrated-backup";

    if (migration_helpers::path_taken(backup)) {
        backup = std::string{destination};
        backup += ".migrated-backup-";
        backup += file::file_io::random_token(6);
    }

    return backup;
}

struct pref_migration::impl {
    std::string base;
    std::string nested;
    std::vector<migration_entry> entries;
    std::size_t step = 0;
    std::vector<moved_aside> conflicts;
    std::vector<std::string> failed;
    bool leftover = false;
};

pref_migration::pref_migration(std::string_view base)
    : impl_(std::make_unique<impl>()) {
    impl_->base = base;
    impl_->nested = file::join({.directory = base, .name = legacy_directory});
    impl_->entries = pref_migration::migration_plan(impl_->base, impl_->nested);
}

pref_migration::~pref_migration() = default;

bool pref_migration::pending() const {
    return impl_->step < impl_->entries.size();
}

void pref_migration::advance() {
    if (!pending()) {
        return;
    }

    const migration_entry &entry = impl_->entries.at(impl_->step);

    ++impl_->step;

    if (migration_helpers::path_taken(entry.destination)) {
        const std::string backup = migration_backup_name(entry.destination);

        if (!migration_helpers::rename_entry(
                {.source = entry.destination, .destination = backup})) {
            impl_->failed.push_back(entry.name);
            return;
        }

        impl_->conflicts.push_back(moved_aside{
            .name = entry.name,
            .backup = migration_helpers::final_segment(backup),
        });
    }

    if (!migration_helpers::rename_entry(
            {.source = entry.source, .destination = entry.destination})) {
        impl_->failed.push_back(entry.name);
    }

    if (!pending()) {
        // Only an empty directory may be removed, so a half-moved nested
        // folder survives untouched for the next launch to retry.
        const bool empty =
            file::file_io::entries(impl_->nested, "*", file::entry_filter::All)
                .empty();

        impl_->leftover = !empty || !file::file_io::remove_quiet(impl_->nested);
    }
}

pref_migration::progress pref_migration::status() const {
    return progress{.step = impl_->step, .total = impl_->entries.size()};
}

bool pref_migration::needed() const { return !impl_->entries.empty(); }

void pref_migration::log_summary() const {
    if (!needed()) {
        return;
    }

    const std::size_t moved = impl_->entries.size() - impl_->failed.size();

    core::log_info(i18n::key::logMigrationMoved, moved);

    for (const moved_aside &conflict : impl_->conflicts) {
        core::log_warning(i18n::key::logMigrationConflict, conflict.name,
                          conflict.backup);
    }

    for (const std::string &name : impl_->failed) {
        core::log_warning(i18n::key::logMigrationEntryFailed, name);
    }

    if (impl_->leftover) {
        core::log_warning(i18n::key::logMigrationLeftover, impl_->nested);
    }
}

void pref_migration::pref_migration_run() {
    const std::string base = paths::pref_directory();

    if (base.empty()) {
        return;
    }

    pref_migration migration{base};

    launch_record::instance().needed = migration.needed();

    while (migration.pending()) {
        migration.advance();
    }

    migration.log_summary();
}

bool pref_migration::pref_migration_was_needed() {
    return launch_record::instance().needed;
}
} // namespace manotete::engine::platform
