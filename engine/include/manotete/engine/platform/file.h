#ifndef MANOTETE_ENGINE_PLATFORM_FILE_H
#define MANOTETE_ENGINE_PLATFORM_FILE_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::engine::platform::file {
/// The kind of filesystem change whose failure the game reports to the player.
enum class file_operation : std::uint8_t { Write = 0, Remove, MakeDir, Copy };

/// Which directory entries a scan reports; the libraries hold both packages and
/// folders, and every caller needs one kind only.
enum class entry_filter : std::uint8_t { All = 0, Files, Directories };

/// One failed filesystem change, queued for the game's shared error dialog.
/// `detail` carries the platform error text for the log and never reaches the
/// dialog, whose body stays localized.
struct file_failure {
    file_operation operation = file_operation::Write;
    std::string path;
    std::string detail;
};

/// Pops the oldest recorded failure. Every failure is already logged where it
/// happens; the game drains this queue once per frame so it can also show the
/// shared error dialog.
std::optional<file_failure> take_failure();

/// Converts a UTF-8 path to the platform's native path representation.
std::filesystem::path native_path(const std::string &utf8);

bool exists(const std::string &path);

/// Tells a folder from a same-named file; `exists` only accepts files.
bool is_directory(const std::string &path);

/// Sorted names inside `directory` matching `pattern` so ids keep one order on
/// every filesystem; a missing folder yields none because it starts empty.
/// The pattern is a view because it is only read by the glob.
std::vector<std::string> entries(const std::string &directory,
                                 std::string_view pattern = "*",
                                 entry_filter filter = entry_filter::All);

/// Android delivers picked files as content:// URIs, which no stdio path API
/// can open; every caller that stages or copies one must check first.
bool is_content_uri(std::string_view path);

/// Returns std::nullopt when the path is not a readable file.
std::optional<std::size_t> size(const std::string &path);

/// Returns std::nullopt when the path cannot be read. The value only carries
/// meaning when compared against an earlier reading of the same path.
std::optional<std::int64_t> modified(const std::string &path);

/// Throws std::runtime_error when the file cannot be read.
std::vector<std::uint8_t> read(const std::string &path);

/// Reads at most `max_bytes` from the start of a file, including Android
/// content URIs, so format sniffing never loads a whole track. Throws
/// std::runtime_error when the file cannot be opened.
std::vector<std::uint8_t> read_prefix(const std::string &path,
                                      std::size_t max_bytes);

/// Reads `size` bytes starting at `offset` into `data`; false when the file
/// cannot be opened or does not hold that range. Streaming a large resource
/// in chunks keeps it out of memory.
bool read_range(const std::string &path, std::uint64_t offset, void *data,
                std::size_t size);

/// A read handle kept open across calls: `read_range` reopens the file every
/// time, which costs more than the read once a sender streams a file chunk by
/// chunk, so streaming belongs here and one-off reads stay on `read_range`.
class stream {
  public:
    /// Opens `path` for reading, or returns null when it cannot be opened.
    static std::unique_ptr<stream> open(const std::string &path);

    ~stream();

    stream(const stream &) = delete;
    stream &operator=(const stream &) = delete;
    stream(stream &&) = delete;
    stream &operator=(stream &&) = delete;

    /// Reads `size` bytes at `offset`; false on a short or failed read, and the
    /// handle stays usable for another offset afterwards.
    bool read_at(std::uint64_t offset, void *data, std::size_t size);

  private:
    stream();

    struct impl;
    std::unique_ptr<impl> impl_;
};

/// Throws std::runtime_error when the file cannot be read.
std::string read_text(const std::string &path);

bool write(const std::string &path, const void *data, std::size_t size);
bool write_text(const std::string &path, std::string_view text);

/// The form of `write_text` for a file whose loss degrades the game instead of
/// breaking it: an activity lock, a staging sibling. It logs a warning and
/// files no failure, so a full or read-only disk opens no dialog per retry.
bool write_text_quiet(const std::string &path, std::string_view text);

/// A sibling temporary file keeps an interrupted save from truncating the
/// previous copy; a failed write or rename throws with the path.
void write_atomic(const std::string &path, const void *data, std::size_t size);

/// The string overload of `write_atomic` for manifests and documents.
void write_atomic_text(const std::string &path, std::string_view text);

/// A unique hidden sibling of `path`; staging there keeps the replacing rename
/// on one filesystem, where it cannot fail halfway across devices.
std::string temp_path(const std::string &path);

/// Lowercase hex for temporary suffixes and copied import ids.
std::string random_token(std::size_t length);

/// Case-insensitive extension check with the dot optional, because package
/// export applies it to text the user typed.
bool has_extension(const std::string &path, std::string_view extension);

/// File name without its directory or extension, for display and stored ids.
std::string stem(const std::string &path);

/// One existing file and the name it is copied or renamed to. Bundling the two
/// is the point: a reversed pair overwrites the source instead of failing, and
/// both members reach SDL's C path API, so each must stay NUL-terminated.
struct path_pair {
    std::string_view source;
    std::string_view destination;
};

bool copy(const path_pair &paths);

/// Streams a copy through SDL IO, including Android content URIs.
bool copy_stream(const path_pair &paths);

/// Removes `path`; true when the path is already gone, because callers delete
/// temporary or optional files unconditionally and absence is the intended end
/// state rather than a failure.
bool remove(const std::string &path);

/// Removes a directory and everything inside it; false when something fails.
/// A directory that is already gone counts as success for the same reason as
/// `remove`.
bool remove_tree(const std::string &path);

/// The form of `remove` for an entry another process can legitimately hold: a
/// staged temporary file, a trashed recording a second window is still reading.
/// It logs a warning and files no failure, because skipping such an entry is
/// the intended outcome rather than something to bother the player with.
bool remove_quiet(const std::string &path);

/// The whole-tree form of `remove_quiet`. A half-deleted tree left by a refusal
/// stays out of the error dialog for the same reason.
bool remove_tree_quiet(const std::string &path);

/// Renames `path_pair::source` to `path_pair::destination`. Callers use it for
/// staging swaps they roll back themselves when this fails, so it logs a
/// warning instead of opening the error dialog that `write` and `remove` feed.
bool rename(const path_pair &paths);

bool make_dir(const std::string &path);

/// Creates exactly one directory level and reports false, filing nothing, when
/// it already exists. `make_dir` succeeds on an existing directory, so this is
/// the only atomic answer to "did I just claim this name, or did another
/// process get here first".
bool make_dir_exclusive(const std::string &path);

/// A directory and one entry inside it, the shape every path in the game is
/// assembled from. A reversed pair inverts a layout silently instead of
/// failing, and the pair reaches SDL's C path API, so each view must stay
/// NUL-terminated.
struct path_child {
    std::string_view directory;
    std::string_view name;
};

std::string join(const path_child &child);
} // namespace manotete::engine::platform::file

#endif // MANOTETE_ENGINE_PLATFORM_FILE_H
