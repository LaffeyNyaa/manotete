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

/// Abandons the probe in flight, so its late answer is never taken for the next
/// request's.
void discard_probe(server_state &state) {
    state.music_probe_token += 1;

    music_length_probe &probe = state.music_probe;
    probe.token = state.music_probe_token;
    probe.path.clear();
    probe.length_ms.reset();
}

void report_probe_failure(std::string_view path) {
    engine::core::log_warning(engine::i18n::key::logUnexpectedError, path);
}

/// Whether the track at `index` can actually be played: a playlist entry whose
/// file never arrived would otherwise be selected and heard as silence.
bool track_available(const play::map &map_data, std::size_t index) {
    return index < map_data.musics.size() &&
           !map_data.musics.at(index).path.empty() &&
           engine::platform::file::exists(map_data.musics.at(index).path);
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

/// Measures the track at `map_index` on the hashing pool. The clock stays
/// stopped until the answer arrives, so a track is never given time its file
/// did not define and the switch to the next one waits until this one really
/// ended. The wire ordinal is the playlist position, which is not the map index
/// once the playlist skips non-global tracks.
void request_probe(server_state &state, std::size_t map_index) {
    session &session_data = *state.owner;

    state.music_length_ms = 0;
    state.music_started_ticks = 0;
    state.music_clock_running = false;
    state.music_probe_token += 1;

    const std::string path = session_data.map.musics.at(map_index).path;

    music_length_probe &probe = state.music_probe;
    probe.token = state.music_probe_token;
    probe.path = path;

    auto slot = std::make_shared<std::atomic<std::uint64_t>>(probe_open);
    probe.length_ms = slot;

    // The task pool copies and destroys a submitted closure on a worker where
    // nothing may throw, so a closure may only hold pointer-sized state: the
    // path travels as shared storage, never as a captured string.
    auto want_path = std::make_shared<std::string>(path);

    bool submitted = false;

    if (session_data.hashes != nullptr) {
        submitted = session_data.hashes->submit({
            .work =
                [slot, want_path] {
                    // The worker thread has no caller to unwind into, so
                    // nothing it runs may escape here; a probe that failed to
                    // compute reads as the zero length an unreadable file
                    // already yields.
                    std::uint64_t milliseconds = 0;

                    try {
                        const double seconds =
                            engine::media::music_length_seconds(*want_path);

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
}
} // namespace

void start_room_music(server_state &state) {
    if (state.owner == nullptr) {
        return;
    }

    session &session_data = *state.owner;

    const std::vector<std::size_t> playlist =
        play::global_playlist(session_data.map);

    const std::optional<std::size_t> ordinal =
        first_available(playlist, session_data.map);

    state.music_length_ms = 0;
    state.music_started_ticks = 0;
    state.music_clock_running = false;

    discard_probe(state);

    if (!ordinal.has_value()) {
        state.music_index = no_music_index;
        return;
    }

    state.music_index = static_cast<std::uint32_t>(*ordinal);
    broadcast_global_music(session_data, state.music_index);
    request_probe(state, playlist.at(*ordinal));
}

void advance_room_music(server_state &state) {
    if (state.owner == nullptr) {
        return;
    }

    session &session_data = *state.owner;
    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (state.music_index == no_music_index) {
        if (now - state.music_retry_ticks >= playlist_retry_interval_ms) {
            state.music_retry_ticks = now;
            start_room_music(state);
        }

        return;
    }

    music_length_probe &probe = state.music_probe;

    if (probe.length_ms != nullptr && probe.token == state.music_probe_token) {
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

        state.music_length_ms = length_ms;
        state.music_started_ticks = now;
        state.music_clock_running = true;
        return;
    }

    if (!state.music_clock_running || state.music_length_ms == 0) {
        return;
    }

    if (now - state.music_started_ticks < state.music_length_ms) {
        return;
    }

    const std::vector<std::size_t> playlist =
        play::global_playlist(session_data.map);

    if (static_cast<std::size_t>(state.music_index) >= playlist.size()) {
        state.music_length_ms = 0;
        state.music_clock_running = false;
        return;
    }

    const std::optional<std::size_t> ordinal =
        next_available(playlist, session_data.map, state.music_index);

    if (!ordinal.has_value()) {
        state.music_length_ms = 0;
        state.music_clock_running = false;
        return;
    }

    state.music_index = static_cast<std::uint32_t>(*ordinal);
    broadcast_global_music(session_data, state.music_index);

    engine::core::log_info(engine::i18n::key::logGlobalMusicAdvanced,
                           static_cast<unsigned long long>(state.music_index));

    request_probe(state, playlist.at(*ordinal));
}

void stop_room_music(server_state &state) {
    state.music_index = no_music_index;
    state.music_length_ms = 0;
    state.music_started_ticks = 0;
    state.music_clock_running = false;

    discard_probe(state);
}

void resume_room_music(server_state &state, std::uint32_t index) {
    if (state.owner == nullptr) {
        return;
    }

    session &session_data = *state.owner;

    const std::vector<std::size_t> playlist =
        play::global_playlist(session_data.map);

    state.music_length_ms = 0;
    state.music_started_ticks = 0;
    state.music_clock_running = false;

    discard_probe(state);

    if (index >= playlist.size() ||
        !track_available(session_data.map, playlist.at(index))) {
        state.music_index = no_music_index;
        return;
    }

    state.music_index = index;
    broadcast_global_music(session_data, index);
    request_probe(state, playlist.at(index));
}

void broadcast_global_music(session &session_data, std::uint32_t index) {
    apply_global_music(session_data, index);

    if (session_data.server_state == nullptr) {
        return;
    }

    message_global_music message{};
    message.index = index;

    session_data.server_state->broadcast(msg::GlobalMusic, &message,
                                         sizeof(message), false);
}
} // namespace manotete::game::net
