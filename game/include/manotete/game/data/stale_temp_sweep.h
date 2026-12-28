#ifndef MANOTETE_GAME_DATA_STALE_TEMP_SWEEP_H
#define MANOTETE_GAME_DATA_STALE_TEMP_SWEEP_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace manotete::game::data {
/// One class of throwaway entry the game leaves behind when it is killed
/// mid-write: a staged save, a partial download, a room's script snapshot. The
/// fields are matched against a directory entry's own name, so a sweep can only
/// ever reach a name this rule describes.
struct stale_entry_rule {
    /// Required leading text of the name; empty matches any name.
    std::string_view prefix;

    /// Required text inside the name, after `prefix`; empty matches any name.
    std::string_view marker;

    /// Required trailing text of the name; empty matches any name.
    std::string_view suffix;

    /// When non-zero, every character after `marker` must be lowercase hex and
    /// this many of them must be there, which is the shape `random_token`
    /// writes.
    std::size_t token_length;

    /// When non-zero, the name must begin with this many lowercase hex
    /// characters, which is the shape a cache file's digest takes.
    std::size_t head_token_length;

    /// Whether a match is a directory removed whole rather than one file.
    bool directory;

    /// Age a match must exceed before it is removed, in seconds, so a second
    /// game instance still writing its own staged files keeps them.
    std::int64_t min_age_seconds;
};

/// One pass over stale throwaway entries, run once per launch. It never walks
/// deeper than one directory level, never follows a symbolic link or a Windows
/// junction, and only removes a regular file or a directory whose name its rule
/// describes exactly.
class stale_temp_sweep {
  public:
    /// Removes the matching entries directly inside `directory`.
    /// @param directory Absolute directory to scan; a missing one yields zero.
    /// @param rule Name rule and age threshold a match must satisfy.
    /// @return How many entries were removed.
    /// @throws std::bad_alloc when a path or name allocates.
    static std::size_t sweep(const std::string &directory,
                             const stale_entry_rule &rule);

    /// Applies `sweep` to `directory` and to the directories below it, up to
    /// `max_depth` levels down, so a staged save inside one library folder is
    /// reached without an unbounded walk. A directory that is a symbolic link
    /// or a Windows junction is never entered.
    /// @param directory Absolute directory to start from.
    /// @param rule Name rule and age threshold a match must satisfy.
    /// @param max_depth How many directory levels below `directory` to enter.
    /// @return How many entries were removed.
    /// @throws std::bad_alloc when a path or name allocates.
    static std::size_t sweep_tree(const std::string &directory,
                                  const stale_entry_rule &rule,
                                  std::size_t max_depth);

  private:
    static bool old_enough(const std::filesystem::path &target,
                           const stale_entry_rule &rule);

    static bool removable(const std::filesystem::path &target,
                          const stale_entry_rule &rule);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_STALE_TEMP_SWEEP_H
