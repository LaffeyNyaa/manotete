#include "manotete/game/play/music.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/play/room.h"

namespace manotete::game::play {
namespace {
/// Which track the director treats as live: its own scene's music or a playlist
/// entry, and whether it loops. The two are always handed over together, and a
/// swap still starts the right file while remembering the wrong rule, so the
/// next advance loops or restarts the wrong track.
struct selection {
    bool scene = false;
    bool loop = false;
};

/// What happened to the audible global track this frame. Four independent flags
/// arrived one after another, so every permutation of a call compiled and
/// picked a different recovery path.
struct track_facts {
    bool loop = false;
    bool failed = false;
    bool ended = false;
    bool advanced = false;
};
} // namespace

struct music_director::impl {
    explicit impl(music_arbitrator &arbitrator_ref)
        : arbitrator(&arbitrator_ref) {}

    music_arbitrator *arbitrator;
    std::string current_id;
    std::string failed_id;
    std::optional<std::size_t> current_index;
    std::uint32_t current_global = net::no_music_index;
    std::uint32_t legacy_global = net::no_music_index;
    bool scene_track = false;
    bool looping = false;

    /// Starts the track at `index`; the engine fades the previous one out and
    /// then the new one in, so a switch never cuts the sound.
    /// @param map Map entity read or compared during the call.
    /// @param index Zero-based index into the surrounding list.
    /// @param flags Panel visibility flags deciding which overlays are active.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @param global_index Index across the whole list, not just the visible
    /// page.
    void start(const play::map &map, std::size_t index, selection flags,
               engine::media::audio &audio, std::uint32_t global_index) {
        const play::music &track = map.musics.at(index);

        try {
            audio.play_music(track.path, track.gain, flags.loop);
        } catch (const std::exception &) {
            // A failed start does not own the output, and another director's
            // audible track must survive it: stopping here would fade that
            // track out and drop its token, leaving it unreachable forever.
            if (arbitrator->free_or_owned_by(this)) {
                audio.stop_music();
                arbitrator->release(this);
            }

            failed_id = track.id;
            reset();
            return;
        }

        arbitrator->claim(this);
        current_id = track.id;
        current_index = index;
        current_global = global_index;
        scene_track = flags.scene;
        looping = flags.loop;
    }

    /// Holds the track already selected instead of restarting it. Looping on
    /// also restarts a track that reached its end, which is how silence after
    /// the last sample turns back into the same music with a fade-in.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @param flags Panel visibility flags deciding which overlays are active.
    /// @param ended True once the recorded or streamed item has finished.
    /// @param global_index Index across the whole list, not just the visible
    /// page.
    void hold(engine::media::audio &audio, selection flags, bool ended,
              std::uint32_t global_index) {
        current_global = global_index;
        scene_track = flags.scene;

        if (!flags.loop) {
            if (looping) {
                audio.set_music_loop(false);
                looping = false;
            }

            return;
        }

        if (!looping || ended) {
            audio.set_music_loop(true);
            looping = true;
        }
    }

    void reset() {
        current_id.clear();
        current_index = std::nullopt;
        current_global = net::no_music_index;
        scene_track = false;
        looping = false;
    }

    void reset_all() {
        reset();
        failed_id.clear();
        legacy_global = net::no_music_index;
    }

    /// True when this director may restart its track on the engine: nobody else
    /// holds the output and the engine no longer has music playing, which is
    /// how a track stopped behind the director's back comes back instead of
    /// staying silent.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool may_restart(engine::media::audio &audio) const {
        return arbitrator->free_or_owned_by(this) && !audio.music_active();
    }

    /// Fades out the audible track when this director is the one that started
    /// it.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    void release(engine::media::audio &audio) {
        arbitrator->release_music(audio, this);
    }

    /// Holds the scene's own track when it already matches, switches when it
    /// does not, and reports whether the update is decided.
    /// @param map Map entity read or compared during the call.
    /// @param scene_index Borrowed std::optional<std::size_t> supplied by the
    /// caller.
    /// @param failed_now True to enable failed now; false to leave it off.
    /// @param ended True once the recorded or streamed item has finished.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @param global_index Index across the whole list, not just the visible
    /// page.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool scene_track_handled(const play::map &map,
                             std::optional<std::size_t> scene_index,
                             bool failed_now, bool ended,
                             engine::media::audio &audio,
                             std::uint32_t global_index) {
        const bool scene_ended = ended && !failed_now && scene_track;

        if (!scene_index || scene_ended) {
            return false;
        }

        const play::music &track = map.musics.at(*scene_index);

        if (current_id == track.id) {
            if (failed_now) {
                return false;
            }

            if (!ended && may_restart(audio)) {
                start(map, *scene_index, {.scene = true, .loop = true}, audio,
                      global_index);
            } else {
                hold(audio, {.scene = true, .loop = true}, ended, global_index);
            }

            return true;
        }

        if (track.id == failed_id) {
            return false;
        }

        start(map, *scene_index, {.scene = true, .loop = true}, audio,
              global_index);

        return true;
    }

    /// The playlist slot the server's index points at; without one, the legacy
    /// slot the director advanced to itself, and `index` follows it.
    /// @param playlist Ordered tracks or recordings to apply.
    /// @param global_index Index across the whole list, not just the visible
    /// page.
    /// @param advance_at_end True to enable advance at end; false to leave it
    /// off.
    /// @param index Zero-based index into the surrounding list.
    /// @return The requested value, or nullopt when none is available.
    std::optional<std::size_t>
    playlist_position(const std::vector<std::size_t> &playlist,
                      std::uint32_t global_index, bool advance_at_end,
                      std::uint32_t &index) const {
        if (global_index != net::no_music_index &&
            static_cast<std::size_t>(global_index) < playlist.size()) {
            return static_cast<std::size_t>(global_index);
        }

        if (advance_at_end && legacy_global != net::no_music_index &&
            static_cast<std::size_t>(legacy_global) < playlist.size()) {
            index = legacy_global;
            return static_cast<std::size_t>(legacy_global);
        }

        return std::nullopt;
    }

    /// True when the host may move to the next global track: the audible one is
    /// exactly the track the index points at, it ended, and nothing failed.
    /// @param map Map entity read or compared during the call.
    /// @param playlist Ordered tracks or recordings to apply.
    /// @param position Borrowed std::optional<std::size_t> supplied by the
    /// caller.
    /// @param global_index Index across the whole list, not just the visible
    /// page.
    /// @param ended True once the recorded or streamed item has finished.
    /// @param failed_now True to enable failed now; false to leave it off.
    /// @return True when the operation succeeded; false on refusal or failure.
    [[nodiscard]] bool host_should_advance(
        const play::map &map, const std::vector<std::size_t> &playlist,
        std::optional<std::size_t> position, std::uint32_t global_index,
        bool ended, bool failed_now) const {
        return position.has_value() && !scene_track && ended && !failed_now &&
               current_global == global_index &&
               current_index == playlist.at(*position) &&
               current_id == map.musics.at(playlist.at(*position)).id;
    }

    [[nodiscard]] bool usable_track(const play::map &map,
                                    std::size_t candidate) const {
        return candidate < map.musics.size() &&
               !map.musics.at(candidate).path.empty() &&
               map.musics.at(candidate).id != failed_id;
    }

    /// The track to play for `position`, falling forward through the playlist
    /// when that slot is unusable; without a position, the first usable one.
    /// @param map Map entity read or compared during the call.
    /// @param playlist Ordered tracks or recordings to apply.
    /// @param position Borrowed std::optional<std::size_t> supplied by the
    /// caller.
    /// @param index Zero-based index into the surrounding list.
    /// @return The requested value, or nullopt when none is available.
    std::optional<std::size_t> desired_track(
        const play::map &map, const std::vector<std::size_t> &playlist,
        std::optional<std::size_t> position, std::uint32_t &index) const {
        if (!position.has_value()) {
            for (std::size_t ordinal = 0; ordinal < playlist.size();
                 ++ordinal) {
                if (usable_track(map, playlist.at(ordinal))) {
                    index = static_cast<std::uint32_t>(ordinal);
                    return std::optional<std::size_t>{playlist.at(ordinal)};
                }
            }

            return std::nullopt;
        }

        if (usable_track(map, playlist.at(*position))) {
            return playlist.at(*position);
        }

        for (std::size_t offset = 1; offset < playlist.size(); ++offset) {
            const std::size_t ordinal = (*position + offset) % playlist.size();

            if (usable_track(map, playlist.at(ordinal))) {
                index = static_cast<std::uint32_t>(ordinal);
                return std::optional<std::size_t>{playlist.at(ordinal)};
            }
        }

        return std::nullopt;
    }

    /// Keeps the audible global track: restart it when the engine lost it, hold
    /// it while it runs, and loop or re-start it once it ended.
    /// @param map Map entity read or compared during the call.
    /// @param track Count or index used by track.
    /// @param facts Read-only track_facts borrowed for the call.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @param global_index Index across the whole list, not just the visible
    /// page.
    void apply_global_track(const play::map &map, std::size_t track,
                            const track_facts &facts,
                            engine::media::audio &audio,
                            std::uint32_t global_index) {
        const bool same =
            current_index == track && current_id == map.musics.at(track).id;

        if (!same || facts.failed) {
            start(map, track, {.scene = false, .loop = facts.loop}, audio,
                  global_index);

            return;
        }

        if (!facts.ended && !facts.advanced) {
            if (may_restart(audio)) {
                start(map, track, {.scene = false, .loop = facts.loop}, audio,
                      global_index);

                return;
            }

            hold(audio, {.scene = false, .loop = facts.loop}, false,
                 global_index);

            return;
        }

        if (facts.loop || facts.advanced) {
            hold(audio, {.scene = false, .loop = true}, true, global_index);
            return;
        }

        start(map, track, {.scene = false, .loop = false}, audio, global_index);
    }
};

music_director::music_director(music_arbitrator &arbitrator)
    : impl_(std::make_unique<impl>(arbitrator)) {}

music_director::~music_director() { impl_->arbitrator->release(impl_.get()); }

music_update_result music_director::update(const play::map &map,
                                           std::optional<int> scene,
                                           engine::media::audio &audio,
                                           std::uint32_t global_index,
                                           bool advance_at_end) {
    music_update_result result{.index = global_index, .advanced = false};

    // The map editor's music preview owns the audible track; starting or
    // switching here would fade its track out behind the editor's back, so the
    // director stays quiet and picks its own music up once the token is free.
    if (!impl_->arbitrator->free_or_owned_by(impl_.get())) {
        return result;
    }

    const bool failed_now = audio.music_failed();
    const bool ended = audio.music_ended();

    if (failed_now && !impl_->current_id.empty()) {
        impl_->failed_id = impl_->current_id;
    }

    const std::optional<std::size_t> scene_index = track_for_scene(map, scene);

    if (impl_->scene_track_handled(map, scene_index, failed_now, ended, audio,
                                   global_index)) {
        return result;
    }

    const std::vector<std::size_t> playlist = global_playlist(map);

    std::optional<std::size_t> position = impl_->playlist_position(
        playlist, global_index, advance_at_end, result.index);

    if (advance_at_end && position.has_value() &&
        impl_->host_should_advance(map, playlist, position, result.index, ended,
                                   failed_now)) {
        position = (*position + 1U) % playlist.size();
        result.index = static_cast<std::uint32_t>(*position);
        result.advanced = true;
    }

    std::optional<std::size_t> desired;

    if (position.has_value() || advance_at_end) {
        desired = impl_->desired_track(map, playlist, position, result.index);
    }

    if (!desired.has_value()) {
        if (!impl_->current_id.empty()) {
            impl_->release(audio);
            impl_->reset();
        }

        return result;
    }

    if (advance_at_end && global_index == net::no_music_index) {
        impl_->legacy_global = result.index;
    }

    impl_->apply_global_track(map, *desired,
                              {
                                  .loop = !advance_at_end,
                                  .failed = failed_now,
                                  .ended = ended,
                                  .advanced = result.advanced,
                              },
                              audio, result.index);

    return result;
}

void music_director::stop(engine::media::audio &audio) {
    impl_->release(audio);
    impl_->reset_all();
}

std::vector<std::size_t> global_playlist(const play::map &map) {
    std::vector<std::size_t> result;

    for (std::size_t index = 0; index < map.musics.size(); ++index) {
        if (map.musics.at(index).global) {
            result.push_back(index);
        }
    }

    return result;
}

std::optional<std::size_t> track_for_scene(const play::map &map,
                                           std::optional<int> scene) {
    if (!scene.has_value() ||
        static_cast<std::size_t>(*scene) >= map.scenes.size()) {
        return std::nullopt;
    }

    const std::string &id =
        map.scenes.at(static_cast<std::size_t>(*scene)).music_id;

    if (id.empty()) {
        return std::nullopt;
    }

    for (std::size_t index = 0; index < map.musics.size(); ++index) {
        if (map.musics.at(index).id == id &&
            !map.musics.at(index).path.empty()) {
            return index;
        }
    }

    return std::nullopt;
}
} // namespace manotete::game::play
