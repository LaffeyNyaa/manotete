#include "manotete/game/recording/paths.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"

namespace manotete::game::recording {
namespace {
namespace file = engine::platform::file;
namespace fs = std::filesystem;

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

/// A proposed path component and the stand-in when it sanitizes away; bundled
/// so a swapped pair cannot compile.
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

template <int pad_width> std::string pad_number(std::int64_t value) {
    constexpr auto width = static_cast<std::size_t>(pad_width);

    std::string text = std::to_string(value);

    if (text.size() < width) {
        text.insert(0, width - text.size(), '0');
    }

    return text;
}

/// The lock files of one recording directory. Listed through the filesystem
/// iterator instead of the shared glob because a sweep has to see a name that
/// starts with a dot: trusting what a glob decides about hidden entries would
/// silently unlock every recording the glob hides.
/// @param directory Recording directory name, relative to the library root.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc or std::exception when allocating or when file, JSON
/// or engine operations
///         fail.
std::vector<std::string> lock_names(const std::string &directory) {
    std::vector<std::string> found;
    std::error_code error;

    fs::directory_iterator iterator(
        file::file_io::native_path(directory),
        fs::directory_options::skip_permission_denied, error);

    const fs::directory_iterator finish;

    while (!error && iterator != finish) {
        const std::string name = entry_name(iterator->path().string());

        if (name.starts_with(lock_file_prefix)) {
            found.push_back(name);
        }

        iterator.increment(error);
    }

    return found;
}

/// Memoizes this process's lock identity in the small state class the project
/// uses in place of a bare mutable file-scope static.
struct activity_identity {
    static std::string_view token();

    std::string identity_token = file::file_io::random_token(8);
};

std::string_view activity_identity::token() {
    static const activity_identity instance;
    return instance.identity_token;
}
} // namespace

std::string recordings_root(const std::string &user_dir) {
    return engine::platform::file::join(
        {.directory = user_dir, .name = recordings_directory_name});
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

std::string numbered_recording_name(std::string_view base,
                                    std::uint64_t index) {
    std::string candidate(base);

    if (index > 1) {
        candidate += " (";
        candidate += std::to_string(index);
        candidate.push_back(')');
    }

    return candidate;
}

std::string claim_recording_directory(const std::string &root,
                                      std::string_view base) {
    if (!file::file_io::make_dir(root)) {
        return {};
    }

    for (std::uint64_t index = 1; index <= max_name_claims; ++index) {
        const std::string candidate = numbered_recording_name(base, index);

        if (file::file_io::make_dir_exclusive(
                file::join({.directory = root, .name = candidate}))) {
            return candidate;
        }
    }

    return {};
}

bool hidden_entry(std::string_view name) {
    return !name.empty() && name.front() == '.';
}

std::string entry_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");

    if (slash == std::string_view::npos) {
        return std::string(path);
    }

    return std::string(path.substr(slash + 1));
}

std::string trash_directory(std::string_view root) {
    return file::join({.directory = root, .name = trash_directory_name});
}

std::string trash_entry_name(const trash_label &label) {
    std::string entry(label.name);

    entry.push_back('.');
    entry.append(label.token);

    return entry;
}

bool trash_recording(const trash_request &request) {
    const std::string trash = trash_directory(request.root);

    if (!file::file_io::make_dir_exclusive(trash) &&
        !file::file_io::is_directory(trash)) {
        return false;
    }

    const std::string entry = trash_entry_name({
        .name = entry_name(request.directory),
        .token = file::file_io::random_token(8),
    });

    return file::file_io::rename({
        .source = request.directory,
        .destination = file::join({.directory = trash, .name = entry}),
    });
}

void sweep_trash(const std::string &root) {
    const std::string trash = trash_directory(root);

    for (const std::string &name :
         file::file_io::entries(trash, "*", file::entry_filter::All)) {
        const std::string entry =
            file::join({.directory = trash, .name = name});

        if (file::file_io::is_directory(entry)) {
            file::file_io::remove_tree_quiet(entry);
        } else {
            file::file_io::remove_quiet(entry);
        }
    }
}

std::int64_t wall_clock_ms() {
    const auto since = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(since).count();
}

std::string_view activity_owner_token() { return activity_identity::token(); }

activity_claim take_activity_claim(const std::string &directory,
                                   std::uint64_t now_ticks) {
    activity_claim claim;

    const std::string name =
        std::string(lock_file_prefix) + std::string(activity_owner_token());

    claim.lock_path = file::join({.directory = directory, .name = name});
    claim.next_beat = now_ticks + lock_beat_ms;
    return claim;
}

bool activity_ops::activity_beat_due(activity_claim &claim,
                                     std::uint64_t now_ticks) {
    if (now_ticks < claim.next_beat) {
        return false;
    }

    claim.next_beat = now_ticks + lock_beat_ms;
    return true;
}

// Lock bookkeeping runs on background workers that must not throw: a beat that
// never lands only costs the staleness window, so an allocation failure here is
// swallowed rather than escaping the worker that carries it.
void write_activity_lock(const activity_claim &claim) noexcept {
    try {
        const std::string text =
            "manotete " + std::to_string(wall_clock_ms()) + "\n";

        file::file_io::write_text_quiet(claim.lock_path, text);
    } catch (const std::exception &error) {
        // A lock beat that never lands only costs the staleness window.
        static_cast<void>(error);
    }
}

void drop_activity_lock(const activity_claim &claim) noexcept {
    try {
        file::file_io::remove_quiet(claim.lock_path);
    } catch (const std::exception &error) {
        // A lock file left behind ages out through the staleness window.
        static_cast<void>(error);
    }
}

bool activity_recent(const activity_clock &clock, std::int64_t written_ms) {
    const std::int64_t age = clock.now_ms - written_ms;

    if (age < 0) {
        return -age <= clock.skew_ms;
    }

    return age < clock.stale_ms;
}

namespace {
/// SDL reports path timestamps in nanoseconds since the epoch, while lock and
/// journal freshness is weighed against the wall clock in milliseconds; reading
/// through this keeps that unit choice in one place.
constexpr std::int64_t time_ns_per_ms = 1'000'000;

std::optional<std::int64_t> modified_ms(const std::string &path) {
    const std::optional<std::int64_t> stamp = file::file_io::modified(path);

    if (!stamp.has_value()) {
        return std::nullopt;
    }

    return *stamp / time_ns_per_ms;
}
} // namespace

bool recording_locked(const std::string &directory) {
    const activity_clock clock{.now_ms = wall_clock_ms()};
    std::vector<std::string> expired;
    bool active = false;

    for (const std::string &name : lock_names(directory)) {
        const std::string lock =
            file::join({.directory = directory, .name = name});

        const std::optional<std::int64_t> stamp = modified_ms(lock);

        // A lock the reader cannot weigh at all came from someone who is
        // certainly still holding the recording.
        if (!stamp.has_value() || activity_recent(clock, *stamp)) {
            active = true;
            continue;
        }

        expired.push_back(lock);
    }

    // A lock nobody rewrote belongs to a window that died without releasing
    // it, and taking it away here keeps a crash from littering every recording
    // it touched with a file no reader believes any more. Removal waits until
    // after the sweep, so the sweep never mutates the names it is reading.
    for (const std::string &lock : expired) {
        file::file_io::remove_quiet(lock);
    }

    return active;
}

bool recording_being_written(const std::string &directory) {
    if (file::file_io::exists(
            file::join({.directory = directory, .name = done_name}))) {
        return false;
    }

    const std::optional<std::int64_t> journal =
        modified_ms(file::join({.directory = directory, .name = events_name}));

    return journal.has_value() &&
           activity_recent({.now_ms = wall_clock_ms()}, *journal);
}

bool format_version_supported(int version) {
    // Every layout from the oldest kept one up reads fine: a journal simply
    // lacks the event kinds its version never recorded.
    return version >= legacy_format_version && version <= format_version;
}
} // namespace manotete::game::recording
