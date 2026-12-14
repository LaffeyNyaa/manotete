#include "manotete/game/recording/paths.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"

namespace manotete::game::recording {
namespace {
constexpr int year_width = 4;
constexpr int component_width = 2;
constexpr int millisecond_width = 3;

bool illegal_file_name_character(unsigned char value) {
    if (value < 0x20 || value == 0x7f) {
        return true;
    }

    switch (value) {
    case '<':
    case '>':
    case ':':
    case '"':
    case '/':
    case '\\':
    case '|':
    case '?':
    case '*':
        return true;
    default:
        return false;
    }
}

/** A proposed path component and the stand-in when it sanitizes away; bundled
    so a swapped pair cannot compile. */
struct component_text {
    std::string_view value;
    std::string_view fallback;
};

std::string sanitize_component(const component_text &text) {
    std::string result;
    result.reserve(text.value.size());

    std::ranges::transform(text.value, std::back_inserter(result),
                           [](char character) {
                               return illegal_file_name_character(
                                          static_cast<unsigned char>(character))
                                          ? '_'
                                          : character;
                           });

    const std::string_view trimmed = engine::core::trim_ascii(result);

    if (trimmed.empty()) {
        return std::string(text.fallback);
    }

    return std::string(trimmed);
}

template <int Width> std::string pad_number(std::int64_t value) {
    constexpr auto width = static_cast<std::size_t>(Width);

    std::string text = std::to_string(value);

    if (text.size() < width) {
        text.insert(0, width - text.size(), '0');
    }

    return text;
}

std::vector<std::string> existing_directories(const std::string &root) {
    return engine::platform::file::entries(
        root, "*", engine::platform::file::entry_filter::Directories);
}
} // namespace

std::string recordings_root(const std::string &user_dir) {
    return engine::platform::file::join(user_dir, recordings_directory_name);
}

std::string recording_name(const recording_labels &labels,
                           std::int64_t unix_ms) {
    const std::string room =
        sanitize_component({.value = labels.room, .fallback = "room"});

    const std::string map =
        sanitize_component({.value = labels.map, .fallback = "map"});

    std::int64_t seconds = unix_ms / 1000;
    std::int64_t millis = unix_ms % 1000;

    if (millis < 0) {
        millis += 1000;
        --seconds;
    }

    const SDL_Time ticks = static_cast<SDL_Time>(seconds) * 1000000000;

    SDL_DateTime date{};

    if (!SDL_TimeToDateTime(ticks, &date, true)) {
        date = {};
    }

    std::string name = room;
    name.push_back('-');
    name += map;
    name.push_back('-');
    name += pad_number<year_width>(date.year);
    name.push_back('-');
    name += pad_number<component_width>(date.month);
    name.push_back('-');
    name += pad_number<component_width>(date.day);
    name.push_back('_');
    name += pad_number<component_width>(date.hour);
    name.push_back('-');
    name += pad_number<component_width>(date.minute);
    name.push_back('-');
    name += pad_number<component_width>(date.second);
    name.push_back('-');
    name += pad_number<millisecond_width>(millis);

    return name;
}

std::string unique_recording_name(const std::string &root,
                                  std::string_view name) {
    std::string base(name);

    const std::vector<std::string> directories = existing_directories(root);

    const auto taken = [&directories](const std::string &candidate) {
        return std::ranges::any_of(
            directories, [&candidate](const std::string &existing) {
                return SDL_strcasecmp(existing.c_str(), candidate.c_str()) == 0;
            });
    };

    if (!taken(base)) {
        return base;
    }

    for (std::uint64_t index = 2;; ++index) {
        std::string candidate = base;
        candidate += " (";
        candidate += std::to_string(index);
        candidate.push_back(')');

        if (!taken(candidate)) {
            return candidate;
        }
    }
}

bool format_version_supported(int version) {
    return version == legacy_format_version || version == format_version;
}
} // namespace manotete::game::recording
