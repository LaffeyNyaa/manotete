#include "manotete/inference/gpu/cache.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
        value *= 0x100000001b3ull;
    }

    return value;
}

namespace {
std::string cache_concat(std::string_view first, std::string_view second) {
    const bool separator = !first.empty() && first.back() != '/' &&
                           first.back() != '\\' && !second.empty() &&
                           second.front() != '/';

    std::string joined;
    joined.reserve(first.size() + second.size() + (separator ? 1u : 0u));
    joined += first;

    if (separator) {
        joined += '/';
    }

    joined += second;
    return joined;
}

#ifdef _WIN32

std::wstring cache_utf16(const std::string &text) {
    const int length =
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);

    if (length <= 0) {
        return {};
    }

    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), length);
    wide.resize(static_cast<std::size_t>(length) - 1u);
    return wide;
}

#endif
} // namespace

std::string cache_join(std::string_view directory, std::string_view name) {
    return cache_concat(directory, name);
}

std::string cache_directory() {
#ifdef _WIN32
    const char *base = std::getenv("APPDATA");
    std::string_view tail = "/Manotete/Manotete/cache/inference-shaders";
#else
    const char *base = std::getenv("XDG_DATA_HOME");
    std::string_view tail = "/Manotete/Manotete/cache/inference-shaders";

    if (base == nullptr || *base == '\0') {
        base = std::getenv("HOME");
        tail = "/.local/share/Manotete/Manotete/cache/inference-shaders";
    }
#endif

    if (base == nullptr || *base == '\0') {
        return {};
    }

    return cache_concat(base, tail);
}

bool cache_make_directory(const std::string &path) {
    if (path.empty()) {
        return false;
    }

#ifdef _WIN32
    const std::wstring wide = cache_utf16(path);

    for (std::size_t index = 1; index < wide.size(); ++index) {
        if (wide.at(index) != L'/' && wide.at(index) != L'\\') {
            continue;
        }

        if (index == 2 && wide.at(1) == L':') {
            continue;
        }

        CreateDirectoryW(wide.substr(0, index).c_str(), nullptr);
    }

    CreateDirectoryW(wide.c_str(), nullptr);
    return true;
#else
    std::string copy = path;

    for (std::size_t index = 1; index < copy.size(); ++index) {
        if (copy[index] != '/') {
            continue;
        }

        copy[index] = '\0';
        mkdir(copy.c_str(), 0700);
        copy[index] = '/';
    }

    mkdir(copy.c_str(), 0700);
    return true;
#endif
}

bool cache_read(const std::string &path, std::vector<std::uint8_t> &out_data) {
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
    FILE *file = std::fopen(path.c_str(), "rb");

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

bool cache_write(const std::string &path, const void *data, std::size_t size) {
    if (data == nullptr && size != 0) {
        return false;
    }

#ifdef _WIN32
    const std::wstring wide = cache_utf16(path);

    if (wide.empty()) {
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

    CloseHandle(file);
    return ok;
#else
    FILE *file = std::fopen(path.c_str(), "wb");

    if (file == nullptr) {
        return false;
    }

    const bool ok = size == 0 || std::fwrite(data, 1, size, file) == size;
    std::fclose(file);
    return ok;
#endif
}
} // namespace manotete::inference::gpu
