#ifndef MANO_GAME_CORE_HEADLESS_OPS_H
#define MANO_GAME_CORE_HEADLESS_OPS_H

#include <stdbool.h>
#include <stddef.h>

/// Imports one map or character package into the user data directory for a
/// headless command-line mode. Logs the localized reason when refused.
/// @param package_path Borrowed archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @return True when the package was imported.
bool mano_headless_import(const char *package_path, size_t package_path_size);

#endif // MANO_GAME_CORE_HEADLESS_OPS_H
