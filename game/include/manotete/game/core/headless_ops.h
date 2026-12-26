#ifndef MANOTETE_GAME_CORE_HEADLESS_OPS_H
#define MANOTETE_GAME_CORE_HEADLESS_OPS_H

#include <string>

namespace manotete::game::core {
/// Package import entry point for the headless command-line modes.
class headless_ops {
  public:
    /// Imports one map or character package into the user data directory.
    /// @param package_path Package file to import.
    /// @return False after logging the already-localized reason when refused.
    /// @throws std::bad_alloc when allocating import buffers fails.
    static bool headless_import(const std::string &package_path);
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_HEADLESS_OPS_H
