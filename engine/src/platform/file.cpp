#include "manotete/engine/platform/file.h"

#include <algorithm>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file_failure.h"

namespace manotete::engine::platform::file {

namespace {

constexpr std::size_t max_recorded_failures = 8;

std::mutex &failure_mutex() {
    static std::mutex value;

    return value;
}

std::deque<file_failure> &failures() {
    static std::deque<file_failure> value;

    return value;
}

std::string last_error() {
    const char *text = SDL_GetError();

    return text == nullptr ? std::string() : std::string(text);
}

/** Queues one failure for the game's error dialog and logs it here, because
    doing both in one place keeps the visible and recorded reasons identical. */
void report_failure(file_operation operation, const std::string &path,
                    const std::string &detail) {
    {
        const std::lock_guard<std::mutex> lock(failure_mutex());

        if (failures().size() >= max_recorded_failures) {
            failures().pop_front();
        }

        failures().push_back(file_failure{operation, path, detail});
    }

    switch (operation) {
    case file_operation::Write:
        core::log_error(i18n::key::logFileWriteFailed, path.c_str(),
                        detail.c_str());

        break;
    case file_operation::Remove:
        core::log_error(i18n::key::logFileRemoveFailed, path.c_str(),
                        detail.c_str());

        break;
    case file_operation::MakeDir:
        core::log_error(i18n::key::logFileMkdirFailed, path.c_str(),
                        detail.c_str());

        break;
    case file_operation::Copy:
        core::log_error(i18n::key::logFileCopyFailed, path.c_str(),
                        detail.c_str());

        break;
    }
}

#ifdef SDL_PLATFORM_ANDROID
// Android's ContentResolver only accepts modes without the stdio "b" suffix,
// and SDL_LoadFile/SDL_SaveFile always append it.
constexpr char input_mode[] = "r";
constexpr char output_mode[] = "w";
#else
constexpr char input_mode[] = "rb";
constexpr char output_mode[] = "wb";
#endif

/** Writes the payload without filing a failure, because `write_atomic` reports
    the target path while `write` reports the path it was given. */
bool write_bytes(const std::string &path, const void *data, std::size_t size,
                 std::string &detail) {
#ifdef SDL_PLATFORM_ANDROID
    if (is_content_uri(path)) {
        SDL_ClearError();
        SDL_IOStream *stream = SDL_IOFromFile(path.c_str(), output_mode);

        if (stream == nullptr) {
            detail = last_error();
            return false;
        }

        const std::size_t written = SDL_WriteIO(stream, data, size);
        detail = last_error();
        const bool failed = SDL_GetIOStatus(stream) == SDL_IO_STATUS_ERROR;
        const bool closed = SDL_CloseIO(stream);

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

    if (!SDL_SaveFile(path.c_str(), data, size)) {
        detail = last_error();
        return false;
    }

    return true;
}

} // namespace

void record_failure(file_operation operation, const std::string &path,
                    const std::string &detail) {
    report_failure(operation, path, detail);
}

std::filesystem::path native_path(const std::string &utf8) {
#ifdef _WIN32
    const int units =
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);

    if (units <= 0) {
        return {};
    }

    std::wstring wide(static_cast<std::size_t>(units), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), units);
    wide.resize(static_cast<std::size_t>(units) - 1);
    return std::filesystem::path(std::move(wide));
#else
    return std::filesystem::path(utf8);
#endif
}

bool exists(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_FILE;
}

bool is_directory(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_DIRECTORY;
}

std::vector<std::string> entries(const std::string &directory,
                                 const char *pattern, entry_filter filter) {
    int count = 0;

    const auto release = [](char **list) { SDL_free(list); };

    std::unique_ptr<char *, decltype(release)> found(
        SDL_GlobDirectory(directory.c_str(), pattern, 0, &count), release);

    if (found == nullptr) {
        return {};
    }

    std::vector<std::string> names;
    names.reserve(static_cast<std::size_t>(count));

    for (int index = 0; index < count; ++index) {
        if (found.get()[index] == nullptr) {
            continue;
        }

        if (filter != entry_filter::All) {
            SDL_PathInfo info;
            const std::string path = join(directory, found.get()[index]);

            if (!SDL_GetPathInfo(path.c_str(), &info)) {
                continue;
            }

            const bool wanted = filter == entry_filter::Files
                                    ? info.type == SDL_PATHTYPE_FILE
                                    : info.type == SDL_PATHTYPE_DIRECTORY;

            if (!wanted) {
                continue;
            }
        }

        names.emplace_back(found.get()[index]);
    }

    std::sort(names.begin(), names.end());
    return names;
}

bool is_content_uri(std::string_view path) {
    return path.rfind("content://", 0) == 0;
}

std::optional<std::size_t> size(const std::string &path) {
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info) ||
        info.type != SDL_PATHTYPE_FILE) {
        return std::nullopt;
    }

    return static_cast<std::size_t>(info.size);
}

std::optional<std::int64_t> modified(const std::string &path) {
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info) ||
        info.type != SDL_PATHTYPE_FILE) {
        return std::nullopt;
    }

    return info.modify_time;
}

std::vector<std::uint8_t> read(const std::string &path) {
#ifdef SDL_PLATFORM_ANDROID
    if (is_content_uri(path)) {
        SDL_ClearError();
        SDL_IOStream *stream = SDL_IOFromFile(path.c_str(), input_mode);

        if (stream == nullptr) {
            throw std::runtime_error("failed to read " + path + ": " +
                                     SDL_GetError());
        }

        std::vector<std::uint8_t> result;
        std::uint8_t buffer[64 * 1024];

        for (;;) {
            const std::size_t count =
                SDL_ReadIO(stream, buffer, sizeof(buffer));

            if (count == 0) {
                break;
            }

            result.insert(result.end(), buffer, buffer + count);
        }

        const bool failed = SDL_GetIOStatus(stream) == SDL_IO_STATUS_ERROR;
        const std::string detail = failed ? last_error() : std::string();

        SDL_CloseIO(stream);

        if (failed) {
            throw std::runtime_error("failed to read " + path + ": " + detail);
        }

        return result;
    }
#endif

    std::size_t size = 0;
    void *data = SDL_LoadFile(path.c_str(), &size);

    if (data == nullptr) {
        throw std::runtime_error("failed to read " + path + ": " +
                                 SDL_GetError());
    }

    std::vector<std::uint8_t> result(static_cast<std::uint8_t *>(data),
                                     static_cast<std::uint8_t *>(data) + size);

    SDL_free(data);
    return result;
}

std::vector<std::uint8_t> read_prefix(const std::string &path,
                                      std::size_t max_bytes) {
    if (max_bytes == 0U) {
        return {};
    }

    SDL_ClearError();

    SDL_IOStream *stream = SDL_IOFromFile(path.c_str(), input_mode);

    if (stream == nullptr) {
        throw std::runtime_error("failed to read " + path + ": " +
                                 SDL_GetError());
    }

    std::vector<std::uint8_t> prefix(max_bytes);
    const std::size_t count = SDL_ReadIO(stream, prefix.data(), prefix.size());
    const bool failed = SDL_GetIOStatus(stream) == SDL_IO_STATUS_ERROR;
    const std::string detail = failed ? last_error() : std::string();

    SDL_CloseIO(stream);

    if (failed) {
        throw std::runtime_error("failed to read " + path + ": " + detail);
    }

    prefix.resize(count);
    return prefix;
}

bool read_range(const std::string &path, std::uint64_t offset, void *data,
                std::size_t size) {
    if (data == nullptr || size == 0 ||
        offset > static_cast<std::uint64_t>(SDL_MAX_SINT64)) {
        return false;
    }

    SDL_IOStream *stream = SDL_IOFromFile(path.c_str(), input_mode);

    if (stream == nullptr) {
        return false;
    }

    const Sint64 start = static_cast<Sint64>(offset);
    const bool seeked = SDL_SeekIO(stream, start, SDL_IO_SEEK_SET) == start;
    const std::size_t count = seeked ? SDL_ReadIO(stream, data, size) : 0;

    SDL_CloseIO(stream);

    return seeked && count == size;
}

std::string read_text(const std::string &path) {
    const std::vector<std::uint8_t> data = read(path);
    return std::string(data.begin(), data.end());
}

bool write(const std::string &path, const void *data, std::size_t size) {
    std::string detail;

    if (!write_bytes(path, data, size, detail)) {
        report_failure(file_operation::Write, path, detail);
        return false;
    }

    return true;
}

bool write_text(const std::string &path, std::string_view text) {
    return write(path, text.data(), text.size());
}

void write_atomic(const std::string &path, const void *data, std::size_t size) {
    const std::string staged = temp_path(path);

    std::string detail;

    if (!write_bytes(staged, data, size, detail)) {
        remove(staged);
        report_failure(file_operation::Write, path, detail);
        throw std::runtime_error("failed to write " + path);
    }

    if (!rename(staged, path)) {
        remove(staged);
        throw std::runtime_error("failed to replace " + path);
    }
}

void write_atomic_text(const std::string &path, std::string_view text) {
    write_atomic(path, text.data(), text.size());
}

std::string temp_path(const std::string &path) {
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
    result.append(random_token(16));
    return result;
}

std::string random_token(std::size_t length) {
    constexpr char digits[] = "0123456789abcdef";

    thread_local std::mt19937_64 engine(std::random_device{}());
    std::uniform_int_distribution<std::size_t> digit(0, 15);

    std::string token(length, '0');

    for (char &character : token) {
        character = digits[digit(engine)];
    }

    return token;
}

bool has_extension(const std::string &path, std::string_view extension) {
    if (extension.empty()) {
        return false;
    }

    const std::size_t length = extension.size();

    if (extension.front() == '.') {
        return path.size() >= length &&
               SDL_strncasecmp(path.c_str() + path.size() - length,
                               extension.data(), length) == 0;
    }

    if (path.size() <= length) {
        return false;
    }

    const std::size_t start = path.size() - length;

    return path[start - 1U] == '.' &&
           SDL_strncasecmp(path.c_str() + start, extension.data(), length) == 0;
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

bool copy(const std::string &source, const std::string &destination) {
    return copy_stream(source, destination);
}

bool copy_stream(const std::string &source, const std::string &destination) {
    SDL_ClearError();

    SDL_IOStream *input = SDL_IOFromFile(source.c_str(), input_mode);

    if (input == nullptr) {
        report_failure(file_operation::Copy, source, last_error());
        return false;
    }

    SDL_ClearError();

    SDL_IOStream *output = SDL_IOFromFile(destination.c_str(), output_mode);

    if (output == nullptr) {
        const std::string detail = last_error();
        SDL_CloseIO(input);
        report_failure(file_operation::Copy, destination, detail);
        return false;
    }

    std::vector<std::uint8_t> buffer(64u * 1024u);
    std::string failed_path;
    std::string detail;
    bool ok = true;

    for (;;) {
        SDL_ClearError();

        const std::size_t count =
            SDL_ReadIO(input, buffer.data(), buffer.size());

        if (count == 0) {
            if (SDL_GetIOStatus(input) == SDL_IO_STATUS_ERROR) {
                ok = false;
                failed_path = source;
                detail = last_error();
            }

            break;
        }

        SDL_ClearError();

        if (SDL_WriteIO(output, buffer.data(), count) != count) {
            ok = false;
            failed_path = destination;
            detail = last_error();
            break;
        }
    }

    SDL_ClearError();
    const bool closed = SDL_CloseIO(output);

    if (ok && !closed) {
        ok = false;
        failed_path = destination;
        detail = last_error();
    }

    SDL_CloseIO(input);

    if (!ok) {
        report_failure(file_operation::Copy, failed_path, detail);
    }

    return ok;
}

bool remove(const std::string &path) {
    SDL_ClearError();

    if (SDL_RemovePath(path.c_str())) {
        return true;
    }

    const std::string detail = last_error();
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info)) {
        return true;
    }

    report_failure(file_operation::Remove, path, detail);
    return false;
}

bool remove_tree(const std::string &path) {
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info)) {
        return true;
    }

    std::error_code error;
    std::filesystem::remove_all(native_path(path), error);

    if (error) {
        report_failure(file_operation::Remove, path, error.message());
        return false;
    }

    return true;
}

bool rename(const std::string &from, const std::string &to) {
    SDL_ClearError();

    if (SDL_RenamePath(from.c_str(), to.c_str())) {
        return true;
    }

    core::log_warning(i18n::key::logFileRenameFailed, from.c_str(),
                      last_error().c_str());

    return false;
}

bool make_dir(const std::string &path) {
    if (path.empty()) {
        return false;
    }

    std::string buffer = path;

    for (std::size_t index = 1; index < buffer.size(); ++index) {
        const char saved = buffer[index];

        if (saved != '/' && saved != '\\') {
            continue;
        }

        buffer[index] = '\0';
        SDL_CreateDirectory(buffer.c_str());
        buffer[index] = saved;
    }

    SDL_ClearError();

    if (SDL_CreateDirectory(buffer.c_str())) {
        return true;
    }

    report_failure(file_operation::MakeDir, path, last_error());
    return false;
}

std::optional<file_failure> take_failure() {
    const std::lock_guard<std::mutex> lock(failure_mutex());

    if (failures().empty()) {
        return std::nullopt;
    }

    file_failure failure = std::move(failures().front());
    failures().pop_front();
    return failure;
}

std::string join(std::string_view directory, std::string_view name) {
    const bool needs_separator = !directory.empty() &&
                                 directory.back() != '/' &&
                                 directory.back() != '\\';

    std::string result;
    result.reserve(directory.size() + name.size() + 1);
    result.append(directory);

    if (needs_separator) {
        result.push_back('/');
    }

    result.append(name);
    return result;
}

} // namespace manotete::engine::platform::file
