#include "mano/game/recording/paths.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/platform/file.h"

namespace mano::game::recording {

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

std::string sanitize_component(const std::string &value, const char *fallback) {
    std::string result;
    result.reserve(value.size());

    for (const char character : value) {
        result.push_back(
            illegal_file_name_character(static_cast<unsigned char>(character))
                ? '_'
                : character);
    }

    const std::size_t first = result.find_first_not_of(' ');

    if (first == std::string::npos) {
        return fallback;
    }

    const std::size_t last = result.find_last_not_of(' ');

    return result.substr(first, last - first + 1);
}

std::string pad_number(std::int64_t value, int width) {
    std::string text = std::to_string(value);

    if (text.size() < static_cast<std::size_t>(width)) {
        text.insert(0, static_cast<std::size_t>(width) - text.size(), '0');
    }

    return text;
}

std::vector<std::string> existing_directories(const std::string &root) {
    std::vector<std::string> result;

    int count = 0;
    char **entries = SDL_GlobDirectory(root.c_str(), "*", 0, &count);

    for (int index = 0; entries != nullptr && index < count; ++index) {
        const std::string path =
            engine::platform::file::join(root, entries[index]);

        SDL_PathInfo info{};

        if (SDL_GetPathInfo(path.c_str(), &info) &&
            info.type == SDL_PATHTYPE_DIRECTORY) {
            result.emplace_back(entries[index]);
        }
    }

    SDL_free(entries);
    return result;
}

} // namespace

std::string recordings_root(const std::string &user_dir) {
    return engine::platform::file::join(user_dir, recordings_directory_name);
}

std::string recording_name(const std::string &room_label,
                           const std::string &map_label, std::int64_t unix_ms) {
    const std::string room = sanitize_component(room_label, "room");
    const std::string map = sanitize_component(map_label, "map");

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
    name += pad_number(date.year, year_width);
    name.push_back('-');
    name += pad_number(date.month, component_width);
    name.push_back('-');
    name += pad_number(date.day, component_width);
    name.push_back('_');
    name += pad_number(date.hour, component_width);
    name.push_back('-');
    name += pad_number(date.minute, component_width);
    name.push_back('-');
    name += pad_number(date.second, component_width);
    name.push_back('-');
    name += pad_number(millis, millisecond_width);

    return name;
}

std::string unique_recording_name(const std::string &root,
                                  const std::string &name) {
    const std::vector<std::string> directories = existing_directories(root);

    const auto taken = [&directories](const std::string &candidate) {
        return std::find(directories.begin(), directories.end(), candidate) !=
               directories.end();
    };

    if (!taken(name)) {
        return name;
    }

    for (std::uint64_t index = 2;; ++index) {
        std::string candidate = name;
        candidate += " (";
        candidate += std::to_string(index);
        candidate.push_back(')');

        if (!taken(candidate)) {
            return candidate;
        }
    }
}

} // namespace mano::game::recording
