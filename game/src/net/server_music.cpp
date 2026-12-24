#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/server.h"
#include "manotete/game/play/music.h"

namespace manotete::game::net {
namespace {
/// What a probe holds until the worker answers; afterwards the slot holds the
/// track length in milliseconds, or zero when the file could not be read.
constexpr std::uint64_t probe_open = std::numeric_limits<std::uint64_t>::max();

/// How long a room that came up without a playlist waits before looking again.
/// The room opens before its map finishes loading, so the playlist is unknown
/// rather than empty at that moment; the wait is short because a map that
/// carries tracks should start within a few frames of arriving.
constexpr std::uint64_t playlist_retry_interval_ms = 250;

void report_probe_failure(std::string_view path) {
    engine::core::log_warning(engine::i18n::key::logUnexpectedError, path);
}

/// Whether the track at `index` can actually be played: a playlist entry whose
/// file never arrived would otherwise be selected and heard as silence.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param index Zero-based index into the surrounding list.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::exception when a file or directory operation fails.
bool track_available(const play::map &map_data, std::size_t index) {
    return index < map_data.musics.size() &&
           !map_data.musics.at(index).path.empty() &&
           engine::platform::file::file_io::exists(
               map_data.musics.at(index).path);
}

std::optional<std::size_t>
first_available(const std::vector<std::size_t> &playlist,
                const play::map &map_data) {
    for (std::size_t ordinal = 0; ordinal < playlist.size(); ++ordinal) {
        if (track_available(map_data, playlist.at(ordinal))) {
            return ordinal;
        }
    }

    return {};
}

/// The next playable track after `after`, wrapping to the start of the playlist
/// once; clients resolve the same ordinals out of their own copy of the map, so
/// nothing but the ordinal travels.
/// @param playlist Ordered tracks or recordings to apply.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param after Count or index used by after.
/// @return The requested value, or nullopt when none is available.
/// @throws std::exception when a called operation fails or allocates.
std::optional<std::size_t>
next_available(const std::vector<std::size_t> &playlist,
               const play::map &map_data, std::size_t after) {
    for (std::size_t step = 1; step <= playlist.size(); ++step) {
        const std::size_t ordinal = (after + step) % playlist.size();

        if (track_available(map_data, playlist.at(ordinal))) {
            return ordinal;
        }
    }

    return {};
}
} // namespace

void server_state::discard_probe() {
    music_probe_token() += 1;

    music_length_probe &probe = music_probe();
    probe.token = music_probe_token();
    probe.path.clear();
    probe.length_ms.reset();
}

void server_state::request_probe(std::size_t map_index) {
    session &session_data = *owner();

    music_length_ms() = 0;
    music_started_ticks() = 0;
    music_clock_running() = false;
    music_probe_token() += 1;

    const std::string path = session_data.room().map.musics.at(map_index).path;

    music_length_probe &probe = music_probe();
    probe.token = music_probe_token();
    probe.path = path;

    auto slot = std::make_shared<std::atomic<std::uint64_t>>(probe_open);
    probe.length_ms = slot;

    // The task pool copies and destroys a submitted closure on a worker where
    // nothing may throw, so a closure may only hold pointer-sized state: the
    // path travels as shared storage, never as a captured string.
    auto want_path = std::make_shared<std::string>(path);

    bool submitted = false;

    if (session_data.context().hashes != nullptr) {
        submitted = session_data.context().hashes->submit({
            .work =
                [slot, want_path] {
                    // The worker thread has no caller to unwind into, so
                    // nothing it runs may escape here; a probe that failed to
                    // compute reads as the zero length an unreadable file
                    // already yields.
                    std::uint64_t milliseconds = 0;

                    try {
                        const double seconds =
                            engine::media::audio::music_length_seconds(
                                *want_path);

                        if (seconds > 0.0) {
                            milliseconds = static_cast<std::uint64_t>(
                                std::llround(seconds * 1000.0));
                        }
                    } catch (const std::exception &) {
                        milliseconds = 0;
                    }

                    slot->store(milliseconds, std::memory_order_release);
                },
            .discard = {},
        });
    }

    if (!submitted) {
        probe.length_ms.reset();
        report_probe_failure(probe.path);
    }
} // namespace

void server_state::start_room_music() {
    if (owner() == nullptr) {
        return;
    }

    session &session_data = *owner();

    const std::vector<std::size_t> playlist =
        play::global_playlist(session_data.room().map);

    const std::optional<std::size_t> ordinal =
        first_available(playlist, session_data.room().map);

    music_length_ms() = 0;
    music_started_ticks() = 0;
    music_clock_running() = false;

    discard_probe();

    if (!ordinal.has_value()) {
        music_index() = no_music_index;
        return;
    }

    music_index() = static_cast<std::uint32_t>(*ordinal);
    broadcast_global_music(music_index());
    request_probe(playlist.at(*ordinal));
}

void server_state::advance_room_music() {
    if (owner() == nullptr) {
        return;
    }

    session &session_data = *owner();
    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (music_index() == no_music_index) {
        if (now - music_retry_ticks() >= playlist_retry_interval_ms) {
            music_retry_ticks() = now;
            start_room_music();
        }

        return;
    }

    music_length_probe &probe = music_probe();

    if (probe.length_ms != nullptr && probe.token == music_probe_token()) {
        const std::uint64_t length_ms =
            probe.length_ms->load(std::memory_order_acquire);

        if (length_ms == probe_open) {
            return;
        }

        probe.length_ms.reset();

        if (length_ms == 0) {
            report_probe_failure(probe.path);
            return;
        }

        music_length_ms() = length_ms;
        music_started_ticks() = now;
        music_clock_running() = true;
        return;
    }

    if (!music_clock_running() || music_length_ms() == 0) {
        return;
    }

    if (now - music_started_ticks() < music_length_ms()) {
        return;
    }

    const std::vector<std::size_t> playlist =
        play::global_playlist(session_data.room().map);

    if (static_cast<std::size_t>(music_index()) >= playlist.size()) {
        music_length_ms() = 0;
        music_clock_running() = false;
        return;
    }

    const std::optional<std::size_t> ordinal =
        next_available(playlist, session_data.room().map, music_index());

    if (!ordinal.has_value()) {
        music_length_ms() = 0;
        music_clock_running() = false;
        return;
    }

    music_index() = static_cast<std::uint32_t>(*ordinal);
    broadcast_global_music(music_index());

    engine::core::log_info(engine::i18n::key::logGlobalMusicAdvanced,
                           static_cast<unsigned long long>(music_index()));

    request_probe(playlist.at(*ordinal));
}

void server_state::stop_room_music() {
    music_index() = no_music_index;
    music_length_ms() = 0;
    music_started_ticks() = 0;
    music_clock_running() = false;

    discard_probe();
}

void server_state::resume_room_music(std::uint32_t index) {
    if (owner() == nullptr) {
        return;
    }

    session &session_data = *owner();

    const std::vector<std::size_t> playlist =
        play::global_playlist(session_data.room().map);

    music_length_ms() = 0;
    music_started_ticks() = 0;
    music_clock_running() = false;

    discard_probe();

    if (index >= playlist.size() ||
        !track_available(session_data.room().map, playlist.at(index))) {
        music_index() = no_music_index;
        return;
    }

    music_index() = index;
    broadcast_global_music(index);
    request_probe(playlist.at(index));
}

void server_state::broadcast_global_music(std::uint32_t index) {
    if (owner() == nullptr) {
        return;
    }

    owner()->apply_global_music(index);

    message_global_music message{};
    message.index = index;

    broadcast(msg::GlobalMusic, &message, sizeof(message), false);
}
} // namespace manotete::game::net
