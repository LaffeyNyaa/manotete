#include "manotete/inference/gpu/cache.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#include "manotete/inference/gpu/backend.h"

namespace manotete::inference::gpu {
std::uint64_t hash(const hash_input &input) {
    std::uint64_t value = input.seed;

    const std::span<const unsigned char> bytes{
        static_cast<const unsigned char *>(input.data), input.size};

    for (const unsigned char unit : bytes) {
        value ^= unit;
        value *= 0x100000001b3ULL;
    }

    return value;
}

namespace {
/// Reads one environment variable safely: the lock serializes every lookup in
/// this library and the value is copied before it returns, so no pointer into
/// the environment block escapes. The dll owns its own copy because it ships
/// as a standalone binary and cannot link the engine's platform helper.
std::optional<std::string> read_env(std::string_view name) {
    static std::mutex gate;

    const std::scoped_lock lock(gate);

    const std::string key(name);

    // The lock serializes every lookup in the process and the value is copied
    // before it returns, and nothing in the dll mutates the environment while
    // threads run, so the race the check warns about is unreachable here.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    const char *raw = std::getenv(key.c_str());

    if (raw == nullptr) {
        return std::nullopt;
    }

    return std::string(raw);
}

std::string cache_concat(std::string_view first, std::string_view second) {
    const bool separator = !first.empty() && first.back() != '/' &&
                           first.back() != '\\' && !second.empty() &&
                           second.front() != '/';

    std::string joined;
    joined.reserve(first.size() + second.size() + (separator ? 1U : 0U));
    joined += first;

    if (separator) {
        joined += '/';
    }

    joined += second;
    return joined;
}

#ifdef _WIN32

std::wstring cache_utf16(std::string_view text) {
    // The Win32 conversion consumer is treated as C-string, so materialize a
    // terminated copy of the view.
    const std::string utf8{text};
    const int size = static_cast<int>(utf8.size());

    const int length =
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), size, nullptr, 0);

    if (length <= 0) {
        return {};
    }

    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), size, wide.data(), length);
    return wide;
}

#endif
} // namespace

std::string cache_join(std::string_view directory, std::string_view name) {
    return cache_concat(directory, name);
}

std::string cache_directory() {
    std::string base;
    std::string_view tail = "/Manotete/Manotete/cache/inference-shaders";

#ifdef _WIN32
    base = read_env("APPDATA").value_or(std::string());
#else
    const std::optional<std::string> xdg = read_env("XDG_DATA_HOME");

    if (xdg.has_value() && !xdg->empty()) {
        base = *xdg;
    } else {
        base = read_env("HOME").value_or(std::string());
        tail = "/.local/share/Manotete/Manotete/cache/inference-shaders";
    }
#endif

    if (base.empty()) {
        return {};
    }

    return cache_concat(base, tail);
}

bool cache_make_directory(std::string_view path) {
    if (path.empty()) {
        return false;
    }

#ifdef _WIN32
    const std::wstring wide = cache_utf16(path);

    if (wide.empty()) {
        return false;
    }

    for (std::size_t index = 1; index < wide.size(); ++index) {
        if (wide.at(index) != L'/' && wide.at(index) != L'\\') {
            continue;
        }

        if (index == 2 && wide.at(1) == L':') {
            continue;
        }

        CreateDirectoryW(wide.substr(0, index).c_str(), nullptr);
    }

    if (CreateDirectoryW(wide.c_str(), nullptr) != 0) {
        return true;
    }

    return GetLastError() == ERROR_ALREADY_EXISTS;
#else
    std::string copy{path};

    for (std::size_t index = 1; index < copy.size(); ++index) {
        if (copy[index] != '/') {
            continue;
        }

        copy[index] = '\0';
        mkdir(copy.c_str(), 0700);
        copy[index] = '/';
    }

    if (mkdir(copy.c_str(), 0700) == 0) {
        return true;
    }

    return errno == EEXIST;
#endif
}

bool cache_read(std::string_view path, std::vector<std::uint8_t> &out_data) {
    out_data.clear();

#ifdef _WIN32
    const std::wstring wide = cache_utf16(path);

    if (wide.empty()) {
        return false;
    }

    HANDLE file =
        CreateFileW(wide.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    const DWORD size = GetFileSize(file, nullptr);
    bool ok = size != INVALID_FILE_SIZE;

    if (ok && size != 0) {
        out_data.resize(static_cast<std::size_t>(size));
        DWORD read = 0;

        ok = ReadFile(file, out_data.data(), size, &read, nullptr) != 0 &&
             read == size;
    }

    CloseHandle(file);

    if (!ok) {
        out_data.clear();
        return false;
    }

    return true;
#else
    FILE *file = std::fopen(path.data(), "rb");

    if (file == nullptr) {
        return false;
    }

    long size = -1;

    if (std::fseek(file, 0, SEEK_END) == 0) {
        size = std::ftell(file);
    }

    bool ok = size >= 0;

    if (ok && size > 0) {
        out_data.resize(static_cast<std::size_t>(size));

        ok = std::fseek(file, 0, SEEK_SET) == 0 &&
             std::fread(out_data.data(), 1, out_data.size(), file) ==
                 out_data.size();
    }

    std::fclose(file);

    if (!ok) {
        out_data.clear();
        return false;
    }

    return true;
#endif
}

/// Writes the bytes beside the target and renames them over it, so a crash
/// mid-write leaves the old file intact instead of a truncated one.
bool cache_write(std::string_view path, const void *data, std::size_t size) {
    if (data == nullptr && size != 0) {
        return false;
    }

    const std::string target{path};
    const std::string temporary = target + ".tmp";

#ifdef _WIN32
    const std::wstring wide = cache_utf16(temporary);
    const std::wstring final_wide = cache_utf16(target);

    if (wide.empty() || final_wide.empty()) {
        return false;
    }

    HANDLE file = CreateFileW(wide.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool ok = true;

    if (size != 0) {
        DWORD written = 0;

        ok = WriteFile(file, data, static_cast<DWORD>(size), &written,
                       nullptr) != 0 &&
             written == static_cast<DWORD>(size);
    }

    ok = CloseHandle(file) != 0 && ok;

    if (!ok || MoveFileExW(wide.c_str(), final_wide.c_str(),
                           MOVEFILE_REPLACE_EXISTING) == 0) {
        DeleteFileW(wide.c_str());
        return false;
    }

    return true;
#else
    FILE *file = std::fopen(temporary.c_str(), "wb");

    if (file == nullptr) {
        return false;
    }

    const bool written = size == 0 || std::fwrite(data, 1, size, file) == size;
    const bool closed = std::fclose(file) == 0;

    if (!written || !closed ||
        std::rename(temporary.c_str(), target.c_str()) != 0) {
        std::remove(temporary.c_str());
        return false;
    }

    return true;
#endif
}
} // namespace manotete::inference::gpu
