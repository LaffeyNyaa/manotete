#ifndef MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_TYPES_H

#include <string>

namespace manotete::engine::platform {
/// One directory entry the migration moves out of the nested pre-0.3.3 layout.
struct migration_entry {
    std::string name;
    std::string source;
    std::string destination;
};
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_PREF_MIGRATION_TYPES_H
