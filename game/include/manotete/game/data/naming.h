#ifndef MANOTETE_GAME_DATA_NAMING_H
#define MANOTETE_GAME_DATA_NAMING_H

#include <cstddef>
#include <string>
#include <string_view>

namespace manotete::game::data {
/// Whether `name` can serve unchanged as a folder and file name on every
/// supported platform: non-empty, within `name_capacity` UTF-8 bytes, no
/// characters or trailing dots a filesystem rejects, and no reserved device
/// name.
bool name_usable(std::string_view name);

/// Whether `id` names exactly one folder inside the library rather than a path:
/// a safe relative path that carries no separator, so joining it under a
/// library prefix can never resolve outside that prefix. Every id read back
/// from a package or a stored document is checked with this before it is
/// joined into a path.
bool id_usable(std::string_view id);

/// Repairs one stored name for use as a folder name: trims it, replaces every
/// rejected character with `_`, drops trailing dots, and truncates it on a
/// UTF-8 boundary. An empty result becomes `fallback`.
std::string name_repair(std::string_view raw, const std::string &fallback);

/// `base` truncated on a UTF-8 boundary so `extra` more bytes still fit within
/// `name_capacity`.
std::string name_fit(std::string_view base, std::size_t extra);

/// One folder's old and new path prefix. The two views travel together: a
/// transposed pair matches nothing and silently leaves every stored path
/// pointing at the folder the rename was supposed to move away from.
struct path_prefix_pair {
    std::string_view from;
    std::string_view to;
};

/// Rewrites `value` from the pair's old prefix to its new one; values outside
/// the prefix are returned unchanged.
/// @throws std::bad_alloc when building the rewritten path allocates.
std::string rewrite_path_prefix(std::string_view value,
                                const path_prefix_pair &prefixes);

/// Renames a storage folder through a temporary name, so changing only the
/// letter case still works on case-insensitive filesystems; false when either
/// step fails, leaving the original folder in place.
/// @throws std::bad_alloc or std::runtime_error on allocation or filesystem
/// access.
bool rename_directory(const std::string &from, const std::string &to);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_NAMING_H
