#ifndef MANOTETE_ENGINE_PLATFORM_FILE_IO_H
#define MANOTETE_ENGINE_PLATFORM_FILE_IO_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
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

/// One existing file and the name it is copied or renamed to. Bundling the two
/// is the point: a reversed pair overwrites the source instead of failing, and
/// both members reach SDL's C path API, so each must stay NUL-terminated.
struct path_pair {
    std::string_view source;
    std::string_view destination;
};

/// A directory and one entry inside it, the shape every path in the game is
/// assembled from. A reversed pair inverts a layout silently instead of
/// failing, and the pair reaches SDL's C path API, so each view must stay
/// NUL-terminated.
struct path_child {
    std::string_view directory;
    std::string_view name;
};

class file_io {
  public:
    static std::filesystem::path native_path(const std::string &utf8);

    static bool exists(const std::string &path);

    /// Tells a folder from a same-named file; `exists` only accepts files.
    /// @return True for a directory, including one sharing a name with a file.
    static bool is_directory(const std::string &path);

    /// Sorted names inside `directory` matching `pattern` so ids keep one order
    /// on every filesystem; a missing folder yields none because it starts
    /// empty. The pattern is a view because it is only read by the glob.
    /// @throws std::bad_alloc when a container or string grows.
    static std::vector<std::string>
    entries(const std::string &directory, std::string_view pattern = "*",
            entry_filter filter = entry_filter::All);

    /// @return True for Android content:// URIs that stdio path APIs cannot
    /// open.
    static bool is_content_uri(std::string_view path);

    /// @return File size in bytes, or nullopt when the path is not a readable
    /// file.
    static std::optional<std::size_t> size(const std::string &path);

    /// Returns std::nullopt when the path cannot be read.
    /// @return Modification timestamp, or nullopt when unreadable; meaningful
    /// only compared with an earlier reading of the same path.
    static std::optional<std::int64_t> modified(const std::string &path);

    /// @throws std::runtime_error when the file cannot be read.
    /// @throws std::bad_alloc on failure.
    static std::vector<std::uint8_t> read(const std::string &path);

    /// Reads at most `max_bytes` from the start of a file, including Android
    /// content URIs, so format sniffing never loads a whole track.
    /// @throws std::runtime_error when the file cannot be opened.
    /// @throws std::bad_alloc on failure.
    static std::vector<std::uint8_t> read_prefix(const std::string &path,
                                                 std::size_t max_bytes);

    /// Reads `size` bytes starting at `offset` into `data`; false when the file
    /// cannot be opened or does not hold that range. Streaming a large resource
    /// in chunks keeps it out of memory.
    static bool read_range(const std::string &path, std::uint64_t offset,
                           void *data, std::size_t size);

    /// @throws std::runtime_error when the file cannot be read.
    /// @throws std::bad_alloc when a container or string grows.
    static std::string read_text(const std::string &path);

    static bool write(const std::string &path, const void *data,
                      std::size_t size);

    static bool write_text(const std::string &path, std::string_view text);

    /// The form of `write_text` for a file whose loss degrades the game instead
    /// of breaking it: an activity lock, a staging sibling. It logs a warning
    /// and files no failure, so a full or read-only disk opens no dialog per
    /// retry.
    static bool write_text_quiet(const std::string &path,
                                 std::string_view text);

    /// A sibling temporary file keeps an interrupted save from truncating the
    /// previous copy; a failed write or rename throws with the path.
    /// @throws std::runtime_error on failure.
    static void write_atomic(const std::string &path, const void *data,
                             std::size_t size);

    /// The string overload of `write_atomic` for manifests and documents.
    static void write_atomic_text(const std::string &path,
                                  std::string_view text);

    /// A unique hidden sibling of `path`; staging there keeps the replacing
    /// rename on one filesystem, where it cannot fail halfway across devices.
    /// @throws std::bad_alloc when a container or string grows.
    static std::string temp_path(const std::string &path);

    /// Lowercase hex for temporary suffixes and copied import ids.
    /// @return Lowercase hexadecimal token of `length` characters.
    static std::string random_token(std::size_t length);

    static bool copy(const path_pair &paths);

    /// Streams a copy through SDL IO, including Android content URIs.
    /// @throws std::bad_alloc when a container or string grows.
    static bool copy_stream(const path_pair &paths);

    /// @return True when the path is gone, including when it was already
    /// absent.
    static bool remove(const std::string &path);

    /// Removes a directory and everything inside it; false when something
    /// fails.
    /// @return False on failure; an already absent directory counts as success.
    /// @throws std::filesystem::filesystem_error on failure.
    static bool remove_tree(const std::string &path);

    /// The form of `remove` for an entry another process can legitimately hold:
    /// a staged temporary file, a trashed recording a second window is still
    /// reading. It logs a warning and files no failure, because skipping such
    /// an entry is the intended outcome rather than something to bother the
    /// player with.
    static bool remove_quiet(const std::string &path);

    /// The whole-tree form of `remove_quiet`. A half-deleted tree left by a
    /// refusal stays out of the error dialog for the same reason.
    /// @throws std::filesystem::filesystem_error on failure.
    static bool remove_tree_quiet(const std::string &path);

    /// Renames `path_pair::source` to `path_pair::destination`. Callers use it
    /// for staging swaps they roll back themselves when this fails, so it logs
    /// a warning instead of opening the error dialog that `write` and `remove`
    /// feed.
    /// @throws std::bad_alloc when a container or string grows.
    static bool rename(const path_pair &paths);

    static bool make_dir(const std::string &path);

    /// `make_dir` succeeds on an existing directory, so this is the only atomic
    /// answer to "did I just claim this name, or did another process get here
    /// first".
    /// @return False, filing nothing, when the directory already exists.
    /// @throws std::filesystem::filesystem_error on failure.
    static bool make_dir_exclusive(const std::string &path);
};
} // namespace manotete::engine::platform::file

#endif // MANOTETE_ENGINE_PLATFORM_FILE_IO_H
