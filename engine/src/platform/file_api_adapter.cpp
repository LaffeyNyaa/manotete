#include "manotete/engine/platform/file_api_adapter.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

#include <SDL3/SDL.h>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/engine/platform/file_io.h"

namespace manotete::engine::platform::file::detail {
void file_api_adapter::io_stream_close::operator()(SDL_IOStream *stream) const {
    SDL_CloseIO(stream);
}

std::string file_api_adapter::last_error() {
    const char *text = SDL_GetError();
    return text == nullptr ? std::string() : std::string(text);
}

void file_api_adapter::report_failure(file_operation operation,
                                      std::string_view path,
                                      const std::string &detail) {
    failure_queue::instance().report(operation, std::string(path), detail);
}

const char *file_api_adapter::c_string(std::string_view text) {
    return text.data();
}

file_api_adapter::stream_ptr
file_api_adapter::open_stream(std::string_view path, std::string_view mode) {
    return stream_ptr{SDL_IOFromFile(c_string(path), c_string(mode))};
}

bool file_api_adapter::write_bytes(const std::string &path, const void *data,
                                   std::size_t size, std::string &detail) {
#ifdef SDL_PLATFORM_ANDROID
    if (file_io::is_content_uri(path)) {
        SDL_ClearError();

        // `release` is a non-const member, so the handle must stay mutable.
        stream_ptr stream = open_stream(path, output_mode);

        if (stream == nullptr) {
            detail = last_error();
            return false;
        }

        const std::size_t written = SDL_WriteIO(stream.get(), data, size);
        detail = last_error();

        const bool failed =
            SDL_GetIOStatus(stream.get()) == SDL_IO_STATUS_ERROR;

        SDL_IOStream *raw = stream.release();
        const bool closed = SDL_CloseIO(raw);

        if (written != size || failed || !closed) {
            if (detail.empty()) {
                detail = last_error();
            }

            return false;
        }

        return true;
    }
#endif

    SDL_ClearError();

    // A symbolic link, junction or other reparse point at the target would let
    // SDL's write follow it to a file the game never chose to touch. The game
    // always writes a freshly staged or freshly computed path, so a link at one
    // is never the intended target.
    if (target_is_link(path)) {
        detail = "refusing to write through a link";
        return false;
    }

    if (!SDL_SaveFile(path.c_str(), data, size)) {
        detail = last_error();
        return false;
    }

    return true;
}

bool file_api_adapter::remove_checked(const std::string &path, bool report) {
    SDL_ClearError();

    if (SDL_RemovePath(path.c_str())) {
        return true;
    }

    const std::string detail = last_error();
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info)) {
        return true;
    }

    if (report) {
        report_failure(file_operation::Remove, path, detail);
    } else {
        core::log_warning(i18n::key::logFileRemoveFailed, path, detail);
    }

    return false;
}

bool file_api_adapter::write_checked(const std::string &path, const void *data,
                                     std::size_t size, bool report) {
    std::string detail;

    if (write_bytes(path, data, size, detail)) {
        return true;
    }

    if (report) {
        report_failure(file_operation::Write, path, detail);
    } else {
        core::log_warning(i18n::key::logFileWriteFailed, path, detail);
    }

    return false;
}

bool file_api_adapter::equals_ignore_case(const case_fold_pair &input) {
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    return SDL_strncasecmp(input.tail.data(), input.extension.data(),
                           input.extension.size()) == 0;
}

bool file_api_adapter::target_is_link(const std::string &path) {
    namespace fs = std::filesystem;

    std::error_code error;

    const fs::file_status status =
        fs::symlink_status(fs::path(file_io::native_path(path)), error);

    if (error) {
        // Nothing exists there yet, or the parent is unreadable; a link cannot
        // be confirmed, so the write proceeds and its own failure is reported.
        return false;
    }

    if (status.type() == fs::file_type::symlink) {
        return true;
    }

#ifdef _WIN32
    // A junction reports itself as a plain directory on Windows, so the reparse
    // attribute is the only way to see it.
    const DWORD attributes =
        GetFileAttributesW(file_io::native_path(path).c_str());

    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return false;
#endif
}
} // namespace manotete::engine::platform::file::detail
