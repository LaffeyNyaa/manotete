#ifndef MANO_GAME_DATA_STALE_TEMP_SWEEP_H
#define MANO_GAME_DATA_STALE_TEMP_SWEEP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// One class of throwaway entry the game leaves behind when it is killed
/// mid-write: a staged save, a partial download, a room's script snapshot.
/// Fields match against a directory entry's own name, so a sweep can only ever
/// reach a name this rule describes.
typedef struct mano_stale_entry_rule {
    /// Required leading text of the name; empty matches any name.
    const char *prefix;

    size_t prefix_size;

    /// Required text inside the name, after `prefix`; empty matches any name.
    const char *marker;

    size_t marker_size;

    /// Required trailing text of the name; empty matches any name.
    const char *suffix;

    size_t suffix_size;

    /// When non-zero, every character after `marker` must be lowercase hex and
    /// this many of them must be there.
    size_t token_length;

    /// When non-zero, the name must begin with this many lowercase hex
    /// characters.
    size_t head_token_length;

    /// Whether a match is a directory removed whole rather than one file.
    bool directory;

    /// Age a match must exceed before it is removed, in seconds.
    int64_t min_age_seconds;
} mano_stale_entry_rule_t;

/// Removes the matching entries directly inside `directory`.
/// @param directory Borrowed absolute directory to scan; a missing one yields
/// zero.
/// @param directory_size Byte count of `directory`.
/// @param rule Name rule and age threshold a match must satisfy.
/// @return How many entries were removed.
size_t mano_stale_temp_sweep_sweep(const char *directory, size_t directory_size,
                                   const mano_stale_entry_rule_t *rule);

/// Applies `sweep` to `directory` and to the directories below it, up to
/// `max_depth` levels down. A directory that is a symbolic link or a Windows
/// junction is never entered.
/// @param directory Borrowed absolute directory to start from.
/// @param directory_size Byte count of `directory`.
/// @param rule Name rule and age threshold a match must satisfy.
/// @param max_depth How many directory levels below `directory` to enter.
/// @return How many entries were removed.
size_t mano_stale_temp_sweep_sweep_tree(const char *directory,
                                        size_t directory_size,
                                        const mano_stale_entry_rule_t *rule,
                                        size_t max_depth);

#endif // MANO_GAME_DATA_STALE_TEMP_SWEEP_H
