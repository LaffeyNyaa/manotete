#include "manotete/engine/platform/file.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file_io.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file_api_adapter.h"

namespace manotete::engine::platform::file {
namespace {
using adapter = detail::file_api_adapter;

using stream_ptr = adapter::stream_ptr;
} // namespace

/// @throws std::bad_alloc or std::filesystem::filesystem_error on failure.
std::filesystem::path file_io::native_path(const std::string &utf8) {
#ifdef _WIN32
    const int units =
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);

    if (units <= 0) {
        return {};
    }

    std::wstring wide(static_cast<std::size_t>(units), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), units);
    wide.resize(static_cast<std::size_t>(units) - 1);
    return {std::move(wide)};
#else
    return {utf8};
#endif
}

std::string file_io::utf8_path(const std::filesystem::path &native) {
    const std::u8string text = native.u8string();
    return {text.begin(), text.end()};
}

std::string file_io::generic_utf8_path(const std::filesystem::path &native) {
    const std::u8string text = native.generic_u8string();
    return {text.begin(), text.end()};
}

std::string file_io::parent_path(const std::string &utf8) {
    return file_io::utf8_path(file_io::native_path(utf8).parent_path());
}

bool file_io::exists(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_FILE;
}

bool file_io::is_directory(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_DIRECTORY;
}

std::vector<std::string> file_io::entries(const std::string &directory,
                                          std::string_view pattern,
                                          entry_filter filter) {
    int count = 0;

    const auto release = [](char **list) {
        SDL_free(static_cast<void *>(list));
    };

    std::unique_ptr<char *, decltype(release)> found(
        SDL_GlobDirectory(directory.c_str(), adapter::c_string(pattern), 0,
                          &count),
        release);

    if (found == nullptr) {
        return {};
    }

    std::vector<std::string> names;
    names.reserve(static_cast<std::size_t>(count));

    const auto present = [](const char *name) { return name != nullptr; };

    const auto wanted = [&directory, filter](const char *name) {
        if (filter == entry_filter::All) {
            return true;
        }

        SDL_PathInfo info;
        const std::string path = join({.directory = directory, .name = name});

        if (!SDL_GetPathInfo(path.c_str(), &info)) {
            return false;
        }

        return filter == entry_filter::Files
                   ? info.type == SDL_PATHTYPE_FILE
                   : info.type == SDL_PATHTYPE_DIRECTORY;
    };

    std::ranges::transform(
        std::views::counted(found.get(), static_cast<std::ptrdiff_t>(count)) |
            std::views::filter(present) | std::views::filter(wanted),
        std::back_inserter(names),
        [](const char *name) { return std::string(name); });

    std::ranges::sort(names);
    return names;
}

bool file_io::is_content_uri(std::string_view path) {
    return path.starts_with("content://");
}

std::optional<std::size_t> file_io::size(const std::string &path) {
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info) ||
        info.type != SDL_PATHTYPE_FILE) {
        return std::nullopt;
    }

    return static_cast<std::size_t>(info.size);
}

std::optional<std::int64_t> file_io::modified(const std::string &path) {
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info) ||
        info.type != SDL_PATHTYPE_FILE) {
        return std::nullopt;
    }

    return info.modify_time;
}

std::vector<std::uint8_t> file_io::read(const std::string &path) {
#ifdef SDL_PLATFORM_ANDROID
    if (file_io::is_content_uri(path)) {
        SDL_ClearError();

        const stream_ptr stream =
            adapter::open_stream(path, adapter::input_mode);

        if (stream == nullptr) {
            throw std::runtime_error("failed to read " + path + ": " +
                                     SDL_GetError());
        }

        std::vector<std::uint8_t> result;
        std::array<std::uint8_t, 64U * 1024U> buffer = {};

        for (;;) {
            const std::size_t count =
                SDL_ReadIO(stream.get(), buffer.data(), buffer.size());

            if (count == 0) {
                break;
            }

            const std::span chunk(buffer.data(), count);

            result.insert(result.end(), chunk.begin(), chunk.end());
        }

        const bool failed =
            SDL_GetIOStatus(stream.get()) == SDL_IO_STATUS_ERROR;

        const std::string detail =
            failed ? adapter::last_error() : std::string();

        if (failed) {
            throw std::runtime_error("failed to read " + path + ": " + detail);
        }

        return result;
    }
#endif

    std::size_t size = 0;

    const auto release = [](void *block) { SDL_free(block); };

    std::unique_ptr<void, decltype(release)> data(
        SDL_LoadFile(path.c_str(), &size), release);

    if (data == nullptr) {
        throw std::runtime_error("failed to read " + path + ": " +
                                 SDL_GetError());
    }

    const std::span<const std::uint8_t> bytes{
        static_cast<const std::uint8_t *>(data.get()), size};

    return {bytes.begin(), bytes.end()};
}

std::vector<std::uint8_t> file_io::read_prefix(const std::string &path,
                                               std::size_t max_bytes) {
    if (max_bytes == 0U) {
        return {};
    }

    SDL_ClearError();

    const stream_ptr stream = adapter::open_stream(path, adapter::input_mode);

    if (stream == nullptr) {
        throw std::runtime_error("failed to read " + path + ": " +
                                 SDL_GetError());
    }

    std::vector<std::uint8_t> prefix(max_bytes);

    const std::size_t count =
        SDL_ReadIO(stream.get(), prefix.data(), prefix.size());

    const bool failed = SDL_GetIOStatus(stream.get()) == SDL_IO_STATUS_ERROR;

    const std::string detail = failed ? adapter::last_error() : std::string();

    if (failed) {
        throw std::runtime_error("failed to read " + path + ": " + detail);
    }

    prefix.resize(count);
    return prefix;
}

bool file_io::read_range(const std::string &path, std::uint64_t offset,
                         void *data, std::size_t size) {
    if (data == nullptr || size == 0 ||
        offset > static_cast<std::uint64_t>(SDL_MAX_SINT64)) {
        return false;
    }

    const stream_ptr stream = adapter::open_stream(path, adapter::input_mode);

    if (stream == nullptr) {
        return false;
    }

    const auto start = static_cast<Sint64>(offset);

    const bool seeked =
        SDL_SeekIO(stream.get(), start, SDL_IO_SEEK_SET) == start;

    const std::size_t count = seeked ? SDL_ReadIO(stream.get(), data, size) : 0;

    return seeked && count == size;
}

struct stream::impl {
    SDL_IOStream *handle = nullptr;
};

stream::stream() : impl_{new impl{}} {}

stream::~stream() {
    if (impl_ != nullptr && impl_->handle != nullptr) {
        SDL_CloseIO(impl_->handle);
    }
}

std::unique_ptr<stream> stream::open(const std::string &path) {
    stream_ptr handle = adapter::open_stream(path, adapter::input_mode);

    if (handle == nullptr) {
        return nullptr;
    }

    std::unique_ptr<stream> opened{new stream{}};
    opened->impl_->handle = handle.release();

    return opened;
}

bool stream::read_at(std::uint64_t offset, void *data, std::size_t byte_count) {
    if (impl_ == nullptr || impl_->handle == nullptr || data == nullptr ||
        byte_count == 0 ||
        offset > static_cast<std::uint64_t>(SDL_MAX_SINT64)) {
        return false;
    }

    const auto start = static_cast<Sint64>(offset);

    if (SDL_SeekIO(impl_->handle, start, SDL_IO_SEEK_SET) != start) {
        return false;
    }

    return SDL_ReadIO(impl_->handle, data, byte_count) == byte_count;
}

std::string file_io::read_text(const std::string &path) {
    const std::vector<std::uint8_t> data = file_io::read(path);
    return {data.begin(), data.end()};
}

bool file_io::write(const std::string &path, const void *data,
                    std::size_t size) {
    return adapter::write_checked(path, data, size, true);
}

bool file_io::write_text(const std::string &path, std::string_view text) {
    return file_io::write(path, text.data(), text.size());
}

bool file_io::write_text_quiet(const std::string &path, std::string_view text) {
    return adapter::write_checked(path, text.data(), text.size(), false);
}

void file_io::write_atomic(const std::string &path, const void *data,
                           std::size_t size) {
    const std::string staged = file_io::temp_path(path);

    std::string detail;

    if (!adapter::write_bytes(staged, data, size, detail)) {
        file_io::remove_quiet(staged);
        adapter::report_failure(file_operation::Write, path, detail);
        throw std::runtime_error("failed to write " + path);
    }

    if (!file_io::rename({.source = staged, .destination = path})) {
        file_io::remove_quiet(staged);
        throw std::runtime_error("failed to replace " + path);
    }
}

void file_io::write_atomic_text(const std::string &path,
                                std::string_view text) {
    file_io::write_atomic(path, text.data(), text.size());
}

std::string file_io::temp_path(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");

    const std::string_view directory =
        slash == std::string::npos
            ? std::string_view()
            : std::string_view(path).substr(0, slash + 1);

    const std::string_view name =
        slash == std::string::npos ? std::string_view(path)
                                   : std::string_view(path).substr(slash + 1);

    std::string result;
    result.reserve(directory.size() + name.size() + 24U);
    result.append(directory).push_back('.');
    result.append(name);
    result.append(".tmp_");
    result.append(file_io::random_token(16));
    return result;
}

std::string file_io::random_token(std::size_t length) {
    constexpr std::string_view digits = "0123456789abcdef";

    thread_local std::mt19937_64 engine(std::random_device{}());
    std::uniform_int_distribution<std::size_t> digit(0, 15);

    std::string token(length, '0');

    for (char &character : token) {
        character = digits.at(digit(engine));
    }

    return token;
}

bool has_extension(const std::string &path, std::string_view extension) {
    if (extension.empty()) {
        return false;
    }

    const std::string_view name{path};

    if (extension.front() == '.') {
        if (path.size() < extension.size()) {
            return false;
        }

        const std::string_view tail =
            name.substr(name.size() - extension.size());

        return adapter::equals_ignore_case(
            {.tail = tail, .extension = extension});
    }

    if (path.size() <= extension.size()) {
        return false;
    }

    const std::size_t start = name.size() - extension.size();
    const std::string_view tail = name.substr(start);

    return name.at(start - 1U) == '.' &&
           adapter::equals_ignore_case({.tail = tail, .extension = extension});
}

std::string stem(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");

    const std::string_view name =
        slash == std::string::npos ? std::string_view(path)
                                   : std::string_view(path).substr(slash + 1);

    const std::size_t dot = name.find_last_of('.');

    if (dot == std::string_view::npos) {
        return std::string(name);
    }

    return std::string(name.substr(0, dot));
}

bool file_io::copy(const path_pair &paths) {
    return file_io::copy_stream(paths);
}

bool file_io::copy_stream(const path_pair &paths) {
    SDL_ClearError();

    const stream_ptr input =
        adapter::open_stream(paths.source, adapter::input_mode);

    if (input == nullptr) {
        adapter::report_failure(file_operation::Copy, paths.source,
                                adapter::last_error());

        return false;
    }

    SDL_ClearError();

    stream_ptr output =
        adapter::open_stream(paths.destination, adapter::output_mode);

    if (output == nullptr) {
        adapter::report_failure(file_operation::Copy, paths.destination,
                                adapter::last_error());

        return false;
    }

    std::vector<std::uint8_t> buffer(std::size_t{64} * 1024);
    std::string failed_path;
    std::string detail;
    bool ok = true;

    for (;;) {
        SDL_ClearError();

        const std::size_t count =
            SDL_ReadIO(input.get(), buffer.data(), buffer.size());

        if (count == 0) {
            if (SDL_GetIOStatus(input.get()) == SDL_IO_STATUS_ERROR) {
                ok = false;
                failed_path = std::string(paths.source);
                detail = adapter::last_error();
            }

            break;
        }

        SDL_ClearError();

        if (SDL_WriteIO(output.get(), buffer.data(), count) != count) {
            ok = false;
            failed_path = std::string(paths.destination);
            detail = adapter::last_error();
            break;
        }
    }

    SDL_ClearError();
    SDL_IOStream *raw_output = output.release();
    const bool closed = SDL_CloseIO(raw_output);

    if (ok && !closed) {
        ok = false;
        failed_path = std::string(paths.destination);
        detail = adapter::last_error();
    }

    if (!ok) {
        adapter::report_failure(file_operation::Copy, failed_path, detail);
    }

    return ok;
}

bool file_io::remove(const std::string &path) {
    return adapter::remove_checked(path, true);
}

bool file_io::remove_tree(const std::string &path) {
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info)) {
        return true;
    }

    std::error_code error;
    std::filesystem::remove_all(file_io::native_path(path), error);

    if (error) {
        adapter::report_failure(file_operation::Remove, path, error.message());
        return false;
    }

    return true;
}

bool file_io::remove_quiet(const std::string &path) {
    return adapter::remove_checked(path, false);
}

bool file_io::remove_tree_quiet(const std::string &path) {
    std::error_code error;
    std::filesystem::remove_all(file_io::native_path(path), error);

    if (error) {
        core::log_warning(i18n::key::logFileRemoveFailed, path,
                          error.message());

        return false;
    }

    return true;
}

bool file_io::rename(const path_pair &paths) {
    SDL_ClearError();

    if (SDL_RenamePath(adapter::c_string(paths.source),
                       adapter::c_string(paths.destination))) {
        return true;
    }

    core::log_warning(i18n::key::logFileRenameFailed, std::string(paths.source),
                      adapter::last_error());

    return false;
}

bool file_io::make_dir(const std::string &path) {
    if (path.empty()) {
        return false;
    }

    std::string buffer = path;

    for (std::size_t slash = buffer.find_first_of("/\\", 1);
         slash != std::string::npos;
         slash = buffer.find_first_of("/\\", slash + 1)) {
        const char saved = buffer.at(slash);

        buffer.at(slash) = '\0';
        SDL_CreateDirectory(buffer.c_str());
        buffer.at(slash) = saved;
    }

    SDL_ClearError();

    if (SDL_CreateDirectory(buffer.c_str())) {
        return true;
    }

    adapter::report_failure(file_operation::MakeDir, path,
                            adapter::last_error());

    return false;
}

bool file_io::make_dir_exclusive(const std::string &path) {
    if (path.empty()) {
        return false;
    }

    std::error_code error;

    const bool created =
        std::filesystem::create_directory(file_io::native_path(path), error);

    return created && !error;
}

std::string join(const path_child &child) {
    const std::string_view directory = child.directory;

    const bool needs_separator = !directory.empty() &&
                                 directory.back() != '/' &&
                                 directory.back() != '\\';

    std::string result;
    result.reserve(directory.size() + child.name.size() + 1);
    result.append(directory);

    if (needs_separator) {
        result.push_back('/');
    }

    result.append(child.name);
    return result;
}
} // namespace manotete::engine::platform::file
