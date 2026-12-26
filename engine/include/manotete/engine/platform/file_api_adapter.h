#ifndef MANOTETE_ENGINE_PLATFORM_FILE_API_ADAPTER_H
#define MANOTETE_ENGINE_PLATFORM_FILE_API_ADAPTER_H

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/file_io_types.h"

namespace manotete::engine::platform::file::detail {
/// The one seam every file operation crosses into the SDL file API: it owns the
/// handle, keeps the C strings that API accepts, and turns a failure into the
/// game's queued dialog entry or a warning line.
class file_api_adapter {
  public:
    /// Closes one SDL handle, so a stream needs no explicit cleanup path.
    struct io_stream_close {
        void operator()(SDL_IOStream *stream) const;
    };

    /// An SDL file handle that closes on every exit path.
    using stream_ptr = std::unique_ptr<SDL_IOStream, io_stream_close>;

    /// The two equal-length slices one SDL case comparison consumes; bundled so
    /// a caller can never hand the bounded tail and the limit swapped.
    struct case_fold_pair {
        std::string_view tail;
        std::string_view extension;
    };

    /// Android's ContentResolver only accepts modes without the stdio "b"
    /// suffix, and SDL_LoadFile/SDL_SaveFile always append it.
#ifdef SDL_PLATFORM_ANDROID
    static constexpr std::string_view input_mode = "r";
    static constexpr std::string_view output_mode = "w";
#else
    static constexpr std::string_view input_mode = "rb";
    static constexpr std::string_view output_mode = "wb";
#endif

    /// @return SDL's last error text, or empty when it recorded none.
    static std::string last_error();

    /// Files one failed operation for the game's shared error dialog.
    /// @throws std::bad_alloc when the queue or a string grows.
    static void report_failure(file_operation operation, std::string_view path,
                               const std::string &detail);

    /// SDL's C string API pins the parameters to bare const char*, so the views
    /// crossing this seam are literal-backed and already null-terminated.
    static const char *c_string(std::string_view text);

    /// Opens `path` through SDL in `mode`.
    /// @throws std::bad_alloc when the handle cannot be allocated.
    static stream_ptr open_stream(std::string_view path, std::string_view mode);

    /// Writes the payload without filing a failure, because `write_atomic`
    /// reports the target path while `write` reports the path it was given.
    /// @throws std::bad_alloc when a string grows.
    static bool write_bytes(const std::string &path, const void *data,
                            std::size_t size, std::string &detail);

    /// `remove` with the failure either filed for the dialog or logged as a
    /// warning, which is the only difference between the two public forms.
    /// @throws std::bad_alloc when a string grows.
    static bool remove_checked(const std::string &path, bool report);

    /// The writing counterpart of `remove_checked`.
    /// @throws std::bad_alloc when a string grows.
    static bool write_checked(const std::string &path, const void *data,
                              std::size_t size, bool report);

    /// @return True when both slices match without case.
    static bool equals_ignore_case(const case_fold_pair &input);

  private:
    /// @return True when `path` itself is a symbolic link, or a Windows
    /// junction or other reparse point, which SDL's file API would follow out
    /// of the directory the game meant to write into.
    /// @throws std::bad_alloc when a path allocates.
    static bool target_is_link(const std::string &path);
};
} // namespace manotete::engine::platform::file::detail

#endif // MANOTETE_ENGINE_PLATFORM_FILE_API_ADAPTER_H
