#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mano::engine::platform::file {

/** The kind of filesystem change whose failure the game reports to the player.
 */
enum class file_operation { Write = 0, Remove, MakeDir, Copy };

/** One failed filesystem change, queued for the game's shared error dialog.
    `detail` carries the platform error text for the log and never reaches the
    dialog, whose body stays localized. */
struct file_failure {
    file_operation operation = file_operation::Write;
    std::string path;
    std::string detail;
};

/** Pops the oldest recorded failure. Every failure is already logged where it
    happens; the game drains this queue once per frame so it can also show the
    shared error dialog. */
std::optional<file_failure> take_failure();

/** Converts a UTF-8 path to the platform's native path representation. */
std::filesystem::path native_path(const std::string &utf8);

bool exists(const std::string &path);

/** Returns std::nullopt when the path is not a readable file. */
std::optional<std::size_t> size(const std::string &path);

/** Returns std::nullopt when the path cannot be read. The value only carries
    meaning when compared against an earlier reading of the same path. */
std::optional<std::int64_t> modified(const std::string &path);

/** Throws std::runtime_error when the file cannot be read. */
std::vector<std::uint8_t> read(const std::string &path);

/** Throws std::runtime_error when the file cannot be read. */
std::string read_text(const std::string &path);

bool write(const std::string &path, const void *data, std::size_t size);
bool write_text(const std::string &path, std::string_view text);
bool copy(const std::string &source, const std::string &destination);

/** Streams a copy through SDL IO, including Android content URIs. */
bool copy_stream(const std::string &source, const std::string &destination);

/** Removes `path`; true when the path is already gone, because callers delete
    temporary or optional files unconditionally and absence is the intended end
    state rather than a failure. */
bool remove(const std::string &path);

/** Removes a directory and everything inside it; false when something fails.
    A directory that is already gone counts as success for the same reason as
    `remove`. */
bool remove_tree(const std::string &path);

/** Renames `from` to `to`. A failure only degrades the voiceprint cache, which
    is an optimization, so it logs a warning instead of opening the error
    dialog that `write` and `remove` feed. */
bool rename(const std::string &from, const std::string &to);

bool make_dir(const std::string &path);
std::string join(std::string_view directory, std::string_view name);

} // namespace mano::engine::platform::file
