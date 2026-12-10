#include "manotete/game/play/music.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/game/play/room.h"

namespace manotete::game::play {
namespace {

constexpr std::size_t no_index = SIZE_MAX;

/** The director that started the track audible right now. Two playbacks own the
    music one after another, the menu backdrop giving way to a replay or to the
    next recording, and the earlier one is torn down without learning that the
    later one took the audio over. Stopping through a non-owner would silence
    the track the newcomer just started, so only the owner reaches the engine.
 */
class track_ownership {
  public:
    const void *&owner() { return owner_; }

  private:
    const void *owner_ = nullptr;
};

const void *&track_owner() {
    static track_ownership instance;
    return instance.owner();
}

} // namespace

struct music_director::impl {
    std::string current_id;
    std::string failed_id;
    std::size_t current_index = no_index;
    std::uint32_t current_global = net::no_music_index;
    std::uint32_t legacy_global = net::no_music_index;
    bool scene_track = false;
    bool looping = false;

    /** Starts the track at `index`; the engine fades the previous one out and
        then the new one in, so a switch never cuts the sound. */
    void start(const play::map &map, std::size_t index, bool scene, bool loop,
               engine::media::audio &audio, std::uint32_t global_index) {
        const play::music &track = map.musics[index];

        try {
            audio.play_music(track.path, track.gain, loop);
        } catch (const std::exception &) {
            // A failed start does not own the output, and another director's
            // audible track must survive it: stopping here would fade that
            // track out and drop its token, leaving it unreachable forever.
            if (track_owner() == this || track_owner() == nullptr) {
                audio.stop_music();
                track_owner() = nullptr;
            }

            failed_id = track.id;
            reset();
            return;
        }

        track_owner() = this;
        current_id = track.id;
        current_index = index;
        current_global = global_index;
        scene_track = scene;
        looping = loop;
    }

    /** Holds the track already selected instead of restarting it. Looping on
        also restarts a track that reached its end, which is how silence after
        the last sample turns back into the same music with a fade-in. */
    void hold(engine::media::audio &audio, bool scene, bool loop, bool ended,
              std::uint32_t global_index) {
        current_global = global_index;
        scene_track = scene;

        if (!loop) {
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
        current_index = no_index;
        current_global = net::no_music_index;
        scene_track = false;
        looping = false;
    }

    void reset_all() {
        reset();
        failed_id.clear();
        legacy_global = net::no_music_index;
    }

    /** True when this director may restart its track on the engine: nobody else
        holds the output and the engine no longer has music playing, which is
        how a track stopped behind the director's back comes back instead of
        staying silent. */
    bool may_restart(engine::media::audio &audio) const {
        return (track_owner() == this || track_owner() == nullptr) &&
               !audio.music_active();
    }

    /** Fades out the audible track when this director is the one that started
        it. */
    void release(engine::media::audio &audio) { release_music(audio, this); }
};

music_director::music_director() : impl_(std::make_unique<impl>()) {}

music_director::~music_director() {
    if (track_owner() == impl_.get()) {
        track_owner() = nullptr;
    }
}

music_update_result music_director::update(const play::map &map, int scene,
                                           engine::media::audio &audio,
                                           std::uint32_t global_index,
                                           bool advance_at_end) {
    music_update_result result{global_index, false};

    // The map editor's music preview owns the audible track; starting or
    // switching here would fade its track out behind the editor's back, so the
    // director stays quiet and picks its own music up once the token is free.
    if (track_owner() != nullptr && track_owner() != impl_.get()) {
        return result;
    }

    const bool failed_now = audio.music_failed();
    const bool ended = audio.music_ended();

    if (failed_now && !impl_->current_id.empty()) {
        impl_->failed_id = impl_->current_id;
    }

    const std::size_t scene_index = track_for_scene(map, scene);
    const bool scene_ended = ended && !failed_now && impl_->scene_track;

    if (scene_index != no_index && !scene_ended) {
        const play::music &track = map.musics[scene_index];

        if (impl_->current_id == track.id) {
            if (!failed_now) {
                if (!ended && impl_->may_restart(audio)) {
                    impl_->start(map, scene_index, true, true, audio,
                                 global_index);
                } else {
                    impl_->hold(audio, true, true, ended, global_index);
                }

                return result;
            }
        } else if (track.id != impl_->failed_id) {
            impl_->start(map, scene_index, true, true, audio, global_index);
            return result;
        }
    }

    const std::vector<std::size_t> playlist = global_playlist(map);
    std::size_t position = no_index;

    if (global_index != net::no_music_index &&
        static_cast<std::size_t>(global_index) < playlist.size()) {
        position = static_cast<std::size_t>(global_index);
    } else if (advance_at_end && impl_->legacy_global != net::no_music_index &&
               static_cast<std::size_t>(impl_->legacy_global) <
                   playlist.size()) {
        position = static_cast<std::size_t>(impl_->legacy_global);
        result.index = impl_->legacy_global;
    }

    if (advance_at_end && ended && !failed_now && !impl_->scene_track &&
        position != no_index && impl_->current_global == result.index &&
        impl_->current_index == playlist[position] &&
        impl_->current_id == map.musics[playlist[position]].id) {
        position = (position + 1U) % playlist.size();
        result.index = static_cast<std::uint32_t>(position);
        result.advanced = true;
    }

    std::size_t desired = no_index;

    if (position != no_index) {
        desired = playlist[position];

        if (desired >= map.musics.size() || map.musics[desired].path.empty() ||
            map.musics[desired].id == impl_->failed_id) {
            desired = no_index;

            for (std::size_t offset = 1; offset < playlist.size(); ++offset) {
                const std::size_t ordinal =
                    (position + offset) % playlist.size();

                const std::size_t candidate = playlist[ordinal];

                if (candidate < map.musics.size() &&
                    !map.musics[candidate].path.empty() &&
                    map.musics[candidate].id != impl_->failed_id) {
                    desired = candidate;
                    position = ordinal;
                    result.index = static_cast<std::uint32_t>(ordinal);
                    break;
                }
            }
        }
    } else if (advance_at_end) {
        for (std::size_t ordinal = 0; ordinal < playlist.size(); ++ordinal) {
            const std::size_t candidate = playlist[ordinal];

            if (candidate < map.musics.size() &&
                !map.musics[candidate].path.empty() &&
                map.musics[candidate].id != impl_->failed_id) {
                desired = candidate;
                result.index = static_cast<std::uint32_t>(ordinal);
                break;
            }
        }
    }

    if (desired == no_index) {
        if (!impl_->current_id.empty()) {
            impl_->release(audio);
            impl_->reset();
        }

        return result;
    }

    if (advance_at_end && global_index == net::no_music_index) {
        impl_->legacy_global = result.index;
    }

    const bool same = impl_->current_index == desired &&
                      impl_->current_id == map.musics[desired].id;

    const bool loop = !advance_at_end;

    if (same && !failed_now) {
        if (!ended && !result.advanced) {
            if (impl_->may_restart(audio)) {
                impl_->start(map, desired, false, loop, audio, result.index);

                return result;
            }

            impl_->hold(audio, false, loop, false, result.index);
            return result;
        }

        if (loop || result.advanced) {
            impl_->hold(audio, false, true, true, result.index);
            return result;
        }

        impl_->start(map, desired, false, false, audio, result.index);
        return result;
    }

    impl_->start(map, desired, false, loop, audio, result.index);
    return result;
}

void music_director::stop(engine::media::audio &audio) {
    impl_->release(audio);
    impl_->reset_all();
}

bool music_owned_by(const void *owner) { return track_owner() == owner; }

void claim_music(const void *owner) { track_owner() = owner; }

void release_music(engine::media::audio &audio, const void *owner) {
    if (track_owner() != owner) {
        return;
    }

    audio.stop_music();
    track_owner() = nullptr;
}

std::vector<std::size_t> global_playlist(const play::map &map) {
    std::vector<std::size_t> result;

    for (std::size_t index = 0; index < map.musics.size(); ++index) {
        if (map.musics[index].global) {
            result.push_back(index);
        }
    }

    return result;
}

std::size_t track_for_scene(const play::map &map, int scene) {
    if (scene < 0 || static_cast<std::size_t>(scene) >= map.scenes.size()) {
        return no_index;
    }

    const std::string &id =
        map.scenes[static_cast<std::size_t>(scene)].music_id;

    if (id.empty()) {
        return no_index;
    }

    for (std::size_t index = 0; index < map.musics.size(); ++index) {
        if (map.musics[index].id == id && !map.musics[index].path.empty()) {
            return index;
        }
    }

    return no_index;
}

} // namespace manotete::game::play
