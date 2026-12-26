#ifndef MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_INTERNAL_TYPES_H

#include <string>

namespace manotete::engine::platform {
/// What the launch's migration did; a state class because the loading screen
/// reads the outcome long after the migration object is gone.
struct launch_record {
    bool needed = false;
};

/// One destination moved aside and the sibling it now lives under.
struct moved_aside {
    std::string name;
    std::string backup;
};
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_INTERNAL_TYPES_H
