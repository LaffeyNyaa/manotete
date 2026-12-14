#ifndef MANOTETE_GAME_RECORDING_RECORDING_IO_H
#define MANOTETE_GAME_RECORDING_RECORDING_IO_H

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/recording_text.h"

namespace manotete::game::recording::recorder_detail {
/** Fills `error` with the localized text of `key`, so a caller can write
    `return fail(error, key);`. */
bool fail(std::string &error, std::string_view key);

/** Reads a journal or definition log as lines; false when it cannot be opened.
 */
bool read_lines(const std::string &path, std::vector<std::string> &out);

/** Index of the last non-empty line, or size() when the file is blank; a torn
    final line left by a crash is skipped instead of rejecting the whole file.
 */
std::size_t last_content_line(const std::vector<std::string> &lines);

/** Appends encoded log lines as-is; on a failed write the file is rolled back
   to its previous length, because a torn line left in the middle would make
   every later append unreadable. */
bool append_lines(const std::string &path,
                  const std::vector<std::string> &lines);

/** Appends one encoded log line; `line` must be terminated by the caller. */
bool append_line(const std::string &path, std::string_view line);
} // namespace manotete::game::recording::recorder_detail

#endif // MANOTETE_GAME_RECORDING_RECORDING_IO_H
