#pragma once

#include <string>
#include <string_view>

namespace manotete::game::data {

/** Whether `name` can serve unchanged as a folder and file name on every
    supported platform: non-empty, within `name_capacity` UTF-8 bytes, no
    characters or trailing dots a filesystem rejects, and no reserved device
    name. */
bool name_usable(std::string_view name);

/** Repairs one stored name for use as a folder name: trims it, replaces every
    rejected character with `_`, drops trailing dots, and truncates it on a
    UTF-8 boundary. An empty result becomes `fallback`. */
std::string name_repair(std::string_view raw, std::string_view fallback);

/** `base` truncated on a UTF-8 boundary so `extra` more bytes still fit within
    `name_capacity`. */
std::string name_fit(std::string_view base, std::size_t extra);

/** Rewrites `value` from the `from` prefix to the `to` prefix; values outside
    the prefix are returned unchanged. */
std::string rewrite_path_prefix(std::string_view value, std::string_view from,
                                std::string_view to);

/** Renames a storage folder through a temporary name, so changing only the
    letter case still works on case-insensitive filesystems; false when either
    step fails, leaving the original folder in place. */
bool rename_directory(const std::string &from, const std::string &to);

} // namespace manotete::game::data
