#include "manotete/game/data/naming.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/text/utf8.h"

namespace manotete::game::data {
namespace {
constexpr std::string_view forbidden = "/\\:*?\"<>|";

constexpr std::array device_names = std::to_array<std::string_view>({
    "con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
    "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
    "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
});

bool reserved_device(std::string_view name) {
    const std::size_t dot = name.find('.');
    const std::string base = engine::core::ascii_lower(name.substr(0, dot));

    return std::ranges::any_of(device_names, [&base](std::string_view device) {
        return base == device;
    });
}

char repair_char(char value) {
    const auto byte = static_cast<unsigned char>(value);

    if (byte < 0x20U || byte == 0x7FU) {
        return '_';
    }

    return forbidden.find(value) == std::string_view::npos ? value : '_';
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

    const bool plain = std::ranges::none_of(name, [](char value) {
        const auto byte = static_cast<unsigned char>(value);

        return byte < 0x20U || byte == 0x7FU ||
               forbidden.find(value) != std::string_view::npos;
    });

    return plain && !reserved_device(name);
}

bool id_usable(std::string_view id) {
    return engine::platform::archive::archive_io::safe_relative(
               std::string(id)) &&
           id.find('/') == std::string_view::npos &&
           id.find('\\') == std::string_view::npos;
}

std::string name_repair(std::string_view raw, const std::string &fallback) {
    std::string value = name_trim(raw);

    std::ranges::transform(value, value.begin(), repair_char);

    while (!value.empty() && (value.back() == '.' || value.back() == ' ')) {
        value.pop_back();
    }

    if (reserved_device(value)) {
        const std::size_t dot = value.find('.');
        value.insert(dot == std::string::npos ? value.size() : dot, 1, '_');
    }

    value.resize(text::utf8_prefix_length(value, name_capacity - 1));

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
        value.resize(
            text::utf8_prefix_length(value, name_capacity - 1 - extra));
    }

    return value;
}

std::string rewrite_path_prefix(std::string_view value,
                                const path_prefix_pair &prefixes) {
    if (prefixes.from.empty() || !value.starts_with(prefixes.from)) {
        return std::string(value);
    }

    std::string result(prefixes.to);
    result.append(value.substr(prefixes.from.size()));

    return result;
}

bool rename_directory(const std::string &from, const std::string &to) {
    if (from == to) {
        return true;
    }

    if (engine::platform::file::file_io::rename(
            {.source = from, .destination = to})) {
        return true;
    }

    const std::string temporary =
        engine::platform::file::file_io::temp_path(from);

    if (!engine::platform::file::file_io::rename(
            {.source = from, .destination = temporary})) {
        return false;
    }

    if (engine::platform::file::file_io::rename(
            {.source = temporary, .destination = to})) {
        return true;
    }

    engine::platform::file::file_io::rename(
        {.source = temporary, .destination = from});

    return false;
}
} // namespace manotete::game::data
