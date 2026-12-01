#include "mano/game/data/naming.h"

#include <array>
#include <cstddef>
#include <random>

#include "mano/engine/platform/file.h"

#include "mano/game/data/model.h"

namespace mano::game::data {

namespace {

constexpr std::string_view forbidden = "/\\:*?\"<>|";

std::string_view device_names[] = {
    "CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4",
    "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
    "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};

char ascii_upper(char value) {
    return value >= 'a' && value <= 'z' ? static_cast<char>(value - ('a' - 'A'))
                                        : value;
}

/** Windows reserves a device name whatever extension follows its base. */
bool reserved_device(std::string_view name) {
    const std::size_t dot = name.find('.');
    const std::string_view base = name.substr(0, dot);

    for (const std::string_view device : device_names) {
        if (base.size() != device.size()) {
            continue;
        }

        bool same = true;

        for (std::size_t index = 0; index < base.size(); ++index) {
            if (ascii_upper(base[index]) != device[index]) {
                same = false;
                break;
            }
        }

        if (same) {
            return true;
        }
    }

    return false;
}

char repair_char(char value) {
    const auto byte = static_cast<unsigned char>(value);

    if (byte < 0x20U || byte == 0x7FU) {
        return '_';
    }

    return forbidden.find(value) == std::string_view::npos ? value : '_';
}

void truncate_utf8(std::string &value, std::size_t limit) {
    if (value.size() <= limit) {
        return;
    }

    std::size_t length = limit;

    while (length > 0 &&
           (static_cast<unsigned char>(value[length]) & 0xC0U) == 0x80U) {
        --length;
    }

    value.resize(length);
}

} // namespace

bool name_usable(std::string_view name) {
    if (name.empty() || name.size() >= name_capacity) {
        return false;
    }

    if (name == "." || name == "..") {
        return false;
    }

    const char last = name.back();

    if (last == '.' || last == ' ') {
        return false;
    }

    for (const char value : name) {
        const auto byte = static_cast<unsigned char>(value);

        if (byte < 0x20U || byte == 0x7FU ||
            forbidden.find(value) != std::string_view::npos) {
            return false;
        }
    }

    return !reserved_device(name);
}

std::string name_repair(std::string_view raw, std::string_view fallback) {
    std::string value = name_trim(raw);

    for (char &character_value : value) {
        character_value = repair_char(character_value);
    }

    while (!value.empty() && (value.back() == '.' || value.back() == ' ')) {
        value.pop_back();
    }

    if (reserved_device(value)) {
        const std::size_t dot = value.find('.');
        value.insert(dot == std::string::npos ? value.size() : dot, 1, '_');
    }

    truncate_utf8(value, name_capacity - 1);

    while (!value.empty() && (value.back() == '.' || value.back() == ' ')) {
        value.pop_back();
    }

    if (value.empty()) {
        value = name_trim(fallback);
    }

    return value;
}

std::string name_fit(std::string_view base, std::size_t extra) {
    std::string value(base);

    if (extra >= name_capacity) {
        value.clear();
    } else {
        truncate_utf8(value, name_capacity - 1 - extra);
    }

    return value;
}

std::string rewrite_path_prefix(std::string_view value, std::string_view from,
                                std::string_view to) {
    if (from.empty() || value.size() < from.size() ||
        value.substr(0, from.size()) != from) {
        return std::string(value);
    }

    std::string result(to);
    result.append(value.substr(from.size()));
    return result;
}

bool rename_directory(const std::string &from, const std::string &to) {
    if (from == to) {
        return true;
    }

    if (engine::platform::file::rename(from, to)) {
        return true;
    }

    static std::random_device device;

    const std::string temporary =
        from + ".manorename_" + std::to_string(device());

    if (!engine::platform::file::rename(from, temporary)) {
        return false;
    }

    if (engine::platform::file::rename(temporary, to)) {
        return true;
    }

    engine::platform::file::rename(temporary, from);
    return false;
}

} // namespace mano::game::data
