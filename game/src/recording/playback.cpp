#include "manotete/game/recording/playback.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback_audio.h"
#include "manotete/game/recording/replay_state.h"

namespace manotete::game::recording {

namespace {

/** Longest frame delta playback accepts; a stall resumes instead of skipping.
 */
constexpr double max_frame_delta_seconds = 0.25;

/** One finished derivation of a room as it looked at a point in time. */
struct replay_derive_result {
    bool initial = false;
    bool ok = false;
    std::uint64_t serial = 0;
    std::uint64_t time_ms = 0;
    std::string error;
    std::string detail;
    std::shared_ptr<const replay_source> source;
    manifest meta;
    play::room room;
    replay_cursor cursor;
    std::vector<std::size_t> voices;
};

/** What the derivation workers deposit and the main thread collects. */
struct replay_derive_sink {
    std::mutex mutex;
    std::deque<std::shared_ptr<replay_derive_result>> results;

    /** The camera the interface asked for while the recording still loaded. */
    std::shared_ptr<std::atomic<int>> camera;
};

void push_result(const std::shared_ptr<replay_derive_sink> &sink,
                 std::shared_ptr<replay_derive_result> result) {
    const std::lock_guard<std::mutex> lock(sink->mutex);
    sink->results.push_back(std::move(result));
}

/** Whether the manifest on disk names another format version, so the load can
    report a version mismatch instead of plain corruption. */
bool format_version_mismatch(const std::string &directory) {
    const std::optional<int> version = manifest_format_version(directory);
    return version.has_value() && !format_version_supported(*version);
}

/** Reads the manifest and every definition, then derives the room at the
    recording start. Runs on a worker thread. */
void run_load_job(const std::shared_ptr<replay_derive_sink> &sink,
                  std::string directory, std::uint64_t history_revision_seed) {
    auto result = std::make_shared<replay_derive_result>();
    result->initial = true;

    try {
        manifest loaded;
        std::string error;

        const std::string manifest_file =
            engine::platform::file::join(directory, manifest_name);

        if (!read_manifest(directory, loaded, error)) {
            const std::string_view key =
                format_version_mismatch(directory)
                    ? engine::i18n::key::recordingErrorVersion
                    : (engine::platform::file::exists(manifest_file)
                           ? engine::i18n::key::recordingErrorCorrupt
                           : engine::i18n::key::recordingErrorOpen);

            result->error = std::string(engine::i18n::tr(key));
            result->detail = std::move(error);
        } else if (loaded.protocol_version >
                   static_cast<int>(net::protocol_version)) {
            result->error = std::string(
                engine::i18n::tr(engine::i18n::key::recordingErrorVersion));

            result->detail =
                std::format("format_version={} protocol_version={}",
                            loaded.format_version, loaded.protocol_version);
        } else {
            replay_source source;

            const bool loaded_source =
                load_replay_source(directory, source, error);

            if (!loaded_source) {
                result->error = std::string(
                    engine::i18n::tr(engine::i18n::key::recordingErrorCorrupt));

                result->detail = std::move(error);
            } else if (source.map.scenes.empty()) {
                result->error = std::string(
                    engine::i18n::tr(engine::i18n::key::recordingErrorCorrupt));

                result->detail = "map has no scene";
            } else {
                if (loaded.duration_ms > 0) {
                    source.duration_ms = loaded.duration_ms;
                }

                const bool voice_synthesis = loaded.voice_synthesis;

                auto owned = std::make_shared<replay_source>(std::move(source));
                std::shared_ptr<const replay_source> shared = owned;

                const int camera =
                    sink->camera != nullptr ? sink->camera->load() : -1;

                replay_cursor cursor;

                result->room = derive_room(*shared, camera, voice_synthesis, 0,
                                           history_revision_seed, cursor);

                result->cursor = cursor;
                result->voices = voices_at(shared->events, 0);
                result->source = std::move(shared);
                result->meta = std::move(loaded);
                result->ok = true;
            }
        }

        if (!result->ok) {
            engine::core::log_warning(engine::i18n::key::logRecordingLoadFailed,
                                      directory.c_str(),
                                      result->detail.c_str());
        }
    } catch (const std::exception &failure) {
        result->ok = false;

        result->error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorOpen));

        result->detail = failure.what();

        engine::core::log_warning(engine::i18n::key::logRecordingLoadFailed,
                                  directory.c_str(), result->detail.c_str());
    }

    push_result(sink, std::move(result));
}

/** Re-derives the room of one recording at a target time and camera scene.
    Runs on a worker thread. */
void run_derive_job(const std::shared_ptr<replay_derive_sink> &sink,
                    const std::shared_ptr<const replay_source> &source,
                    std::uint64_t serial, int camera_scene,
                    bool voice_synthesis, std::uint64_t time_ms,
                    std::uint64_t history_revision_seed) {
    auto result = std::make_shared<replay_derive_result>();
    result->serial = serial;
    result->time_ms = time_ms;

    try {
        replay_cursor cursor;

        result->room = derive_room(*source, camera_scene, voice_synthesis,
                                   time_ms, history_revision_seed, cursor);

        result->cursor = cursor;
        result->voices = voices_at(source->events, time_ms);
        result->ok = true;
    } catch (const std::exception &failure) {
        result->ok = false;
        result->detail = failure.what();
    } catch (...) {
        result->ok = false;
    }

    push_result(sink, std::move(result));
}

/** Formats before music events existed still need a background track, so they
    keep the old local sequence instead of a fixed journal index. */
bool has_music_events(const replay_source &source) {
    for (const event &value : source.events) {
        if (value.kind == event_kind::Music) {
            return true;
        }
    }

    return false;
}

/** The manifest values shown in the window title bar: room and map when both
    are recorded, otherwise whatever identifies the recording. */
std::string compose_room_label(const manifest &meta) {
    if (!meta.room_name.empty() && !meta.map_name.empty() &&
        meta.room_name != meta.map_name) {
        return meta.room_name + " - " + meta.map_name;
    }

    if (!meta.room_name.empty()) {
        return meta.room_name;
    }

    if (!meta.map_name.empty()) {
        return meta.map_name;
    }

    return meta.name;
}

} // namespace

struct playback::impl {
    core::state *game = nullptr;
    std::string directory;
    std::string label;

    std::unique_ptr<engine::core::task_pool> workers;
    std::shared_ptr<replay_derive_sink> sink;
    std::unique_ptr<playback_audio> voices;

    status state = status::Loading;
    std::string error;

    std::shared_ptr<const replay_source> source;
    manifest meta;
    std::uint64_t duration_ms = 0;

    play::room room;
    replay_cursor cursor;
    int camera_scene = -1;

    double position = 0.0;

    /** The playhead the current room still reflects, so a failed seek can fall
        back to it instead of leaving the room and the position disagreeing. */
    double consistent_position = 0.0;

    bool paused = false;
    bool ended = false;
    bool resume_on_unpause = false;
    std::uint64_t last_ns = 0;

    std::uint64_t request_serial = 0;
    bool derive_running = false;
    bool derive_pending = false;
    std::uint64_t requested_time = 0;
    int requested_camera = -1;

    play::music_director music;
    bool legacy_music = false;

    /** The music selection the director was last reconciled with, so the
        per-frame update only reaches it when the recording's ordinal, the
        watched scene or the audible track actually changed. */
    std::uint32_t synced_music_index = net::no_music_index;

    int synced_music_scene = -1;
    bool music_sync_valid = false;

    /** A reconciliation the transition cover deferred; it runs as soon as the
        cover lifts so a track stopped by the outgoing screen comes back. */
    bool music_sync_deferred = false;

    bool music_playing_last = false;

    std::uint64_t position_ms() const;
    bool busy() const;
    bool voice_active() const;

    void update();
    void collect();
    void accept_derive(replay_derive_result &result);
    void request_derive(std::uint64_t time_ms, int camera);
    void pump_derive();
    void apply_listener();
    void reconcile_music(std::uint32_t index);
    void sync_music(std::uint32_t index);
    void start_music();
    void prefetch_assets();
    void snapshot_players();
    void seek_to(double seconds);
    void set_camera(int scene);
    void set_paused(bool value);
};

std::uint64_t playback::impl::position_ms() const {
    return static_cast<std::uint64_t>(position * 1000.0);
}

bool playback::impl::busy() const {
    return state == status::Loading || derive_running || derive_pending ||
           voices->busy();
}

bool playback::impl::voice_active() const {
    return voices->active(position_ms());
}

void playback::impl::update() {
    const std::uint64_t now = SDL_GetTicksNS();
    collect();
    pump_derive();

    if (state != status::Ready || paused || derive_running || derive_pending) {
        voices->pump_history(static_cast<std::uint64_t>(SDL_GetTicks()));
        last_ns = now;
        return;
    }

    double delta =
        last_ns == 0 ? 0.0 : static_cast<double>(now - last_ns) / 1.0e9;

    last_ns = now;
    delta = std::clamp(delta, 0.0, max_frame_delta_seconds);

    if (ended) {
        voices->update(room, duration_ms);
        play::update_sprite_targets(room);
        play::update_animations(room, static_cast<float>(delta));
        return;
    }

    position += delta;

    const double recording = static_cast<double>(duration_ms) / 1000.0;

    if (position >= recording) {
        position = recording;
        ended = true;
    }

    const std::uint64_t target =
        position_ms() > duration_ms ? duration_ms : position_ms();

    apply_events_up_to(room, *source, target, cursor);
    consistent_position = position;
    reconcile_music(room.global_music_index);
    voices->update(room, target);

    play::update_sprite_targets(room);
    play::update_animations(room, static_cast<float>(delta));
}

void playback::impl::collect() {
    std::deque<std::shared_ptr<replay_derive_result>> results;

    {
        const std::lock_guard<std::mutex> lock(sink->mutex);
        results.swap(sink->results);
    }

    while (workers->poll()) {
    }

    for (const std::shared_ptr<replay_derive_result> &result : results) {
        accept_derive(*result);
    }
}

void playback::impl::accept_derive(replay_derive_result &result) {
    if (result.initial) {
        if (!result.ok) {
            state = status::Failed;

            error = result.error.empty()
                        ? std::string(engine::i18n::tr(
                              engine::i18n::key::recordingErrorCorrupt))
                        : std::move(result.error);

            return;
        }

        source = std::move(result.source);
        meta = std::move(result.meta);
        label = compose_room_label(meta);
        duration_ms = source->duration_ms;
        camera_scene = result.room.listener_scene;
        room = std::move(result.room);
        room.voice_synthesis = meta.voice_synthesis;
        cursor = result.cursor;
        legacy_music = !has_music_events(*source);
        position = 0.0;
        consistent_position = 0.0;
        ended = false;
        last_ns = SDL_GetTicksNS();
        state = status::Ready;

        apply_listener();
        prefetch_assets();
        play::update_sprite_targets(room);
        snapshot_players();

        voices->attach(source);

        if (!paused) {
            sync_music(room.global_music_index);
            voices->resume(room, 0, result.voices);
        } else {
            resume_on_unpause = true;
        }

        return;
    }

    derive_running = false;

    if (result.serial != request_serial) {
        pump_derive();
        return;
    }

    if (!result.ok) {
        position = consistent_position;
        ended = position_ms() >= duration_ms;

        const std::string detail =
            result.detail.empty()
                ? std::string(engine::i18n::tr(
                      engine::i18n::key::recordingErrorCorrupt))
                : result.detail;

        engine::core::log_warning(engine::i18n::key::logRecordingLoadFailed,
                                  directory.c_str(), detail.c_str());

        pump_derive();
        return;
    }

    position = static_cast<double>(result.time_ms) / 1000.0;
    consistent_position = position;
    ended = position_ms() >= duration_ms;

    if (room.notice_generation > result.room.notice_generation) {
        result.room.notice_generation = room.notice_generation;
    }

    room = std::move(result.room);
    room.voice_synthesis = meta.voice_synthesis;
    cursor = result.cursor;
    camera_scene = room.listener_scene;

    play::update_sprite_targets(room);
    snapshot_players();

    if (!paused) {
        sync_music(room.global_music_index);
        voices->resume(room, result.time_ms, result.voices);
    } else {
        resume_on_unpause = true;
    }

    pump_derive();
}

void playback::impl::request_derive(std::uint64_t time_ms, int camera) {
    requested_time = time_ms;
    requested_camera = camera;
    derive_pending = true;
    ++request_serial;
    pump_derive();
}

void playback::impl::pump_derive() {
    if (derive_running || !derive_pending || source == nullptr) {
        return;
    }

    derive_pending = false;
    derive_running = true;

    const std::uint64_t serial = request_serial;
    const std::uint64_t time_ms = requested_time;
    const int camera = requested_camera;
    const bool voice_synthesis = meta.voice_synthesis;
    const std::uint64_t revision_seed = room.next_history_revision;

    std::shared_ptr<replay_derive_sink> target_sink = sink;
    std::shared_ptr<const replay_source> current = source;

    const bool submitted =
        workers->submit([target_sink, current, serial, camera, voice_synthesis,
                         time_ms, revision_seed] {
            run_derive_job(target_sink, current, serial, camera,
                           voice_synthesis, time_ms, revision_seed);
        });

    if (!submitted) {
        derive_running = false;
        derive_pending = true;
    }
}

void playback::impl::apply_listener() {
    if (game->audio == nullptr) {
        return;
    }

    if (camera_scene >= 0 &&
        static_cast<std::size_t>(camera_scene) < room.map.scenes.size()) {
        const play::scene &entry =
            room.map.scenes[static_cast<std::size_t>(camera_scene)];

        game->audio->set_listener(entry.position.data(), entry.yaw,
                                  camera_scene, entry.indoor_echo);

        return;
    }

    const std::array<float, 3> origin{};
    game->audio->set_listener(origin.data(), 0.0f, -1, false);
}

void playback::impl::reconcile_music(std::uint32_t index) {
    if (game->audio == nullptr) {
        return;
    }

    const bool active = game->audio->music_active();
    const bool music_ended = music_playing_last && !active;

    music_playing_last = active;

    if (!music_sync_deferred && music_sync_valid &&
        index == synced_music_index && camera_scene == synced_music_scene &&
        !music_ended) {
        return;
    }

    sync_music(index);
}

void playback::impl::sync_music(std::uint32_t index) {
    if (game->audio == nullptr) {
        return;
    }

    // The screen this playback replaces stops every track when the transition
    // commits, so music started while the screen is still covered would be cut
    // and never come back until the next instruction; it starts once entered.
    if (game->transition_pending) {
        music_sync_deferred = true;
        return;
    }

    music_sync_deferred = false;
    music_sync_valid = true;
    synced_music_index = index;
    synced_music_scene = camera_scene;

    const std::uint32_t wanted = legacy_music ? net::no_music_index : index;

    music.update(room.map, camera_scene, *game->audio, wanted, legacy_music);

    music_playing_last = game->audio->music_active();
}

void playback::impl::start_music() { sync_music(room.global_music_index); }

void playback::impl::prefetch_assets() {
    if (game->assets == nullptr) {
        return;
    }

    if (!room.map.thumbnail.empty()) {
        game->assets->prefetch(room.map.thumbnail);
    }

    for (const play::scene &entry : room.map.scenes) {
        if (!entry.image.empty()) {
            game->assets->prefetch(entry.image);
        }
    }

    // Live play preloads every expression sprite before the stage shows a
    // character. A replay must do the same: otherwise an expression change
    // starts its cross-fade before the incoming sprite has a texture, so the
    // outgoing one is faded out instead of held under it and the whole
    // character turns see-through for a moment.
    if (source != nullptr) {
        for (const play::character &character : source->characters) {
            for (const play::expression &item : character.expressions) {
                if (!item.path.empty()) {
                    game->assets->prefetch(item.path);
                }
            }
        }
    }
}

void playback::impl::snapshot_players() {
    for (play::player &member : room.players) {
        member.alpha = member.target_alpha;
        member.x = member.target_x;
        member.x_velocity = 0.0f;
        member.expression_fade = 1.0f;
        member.previous_valid = false;
    }
}

void playback::impl::seek_to(double seconds) {
    if (state != status::Ready || source == nullptr) {
        return;
    }

    const std::uint64_t target = seek_time_ms(seconds, duration_ms);

    position = static_cast<double>(target) / 1000.0;
    ended = false;

    sync_music(music_index_at(*source, target));

    voices->stop();
    request_derive(target, camera_scene);
}

void playback::impl::set_camera(int scene) {
    if (state != status::Ready || source == nullptr) {
        if (state == status::Loading && sink->camera != nullptr && scene >= 0) {
            sink->camera->store(scene);
        }

        return;
    }

    if (scene < 0 ||
        static_cast<std::size_t>(scene) >= room.map.scenes.size() ||
        scene == camera_scene) {
        return;
    }

    camera_scene = scene;
    room.listener_scene = scene;
    apply_listener();

    sync_music(music_index_at(*source, position_ms()));

    voices->stop();
    request_derive(position_ms(), camera_scene);
}

void playback::impl::set_paused(bool value) {
    if (paused == value) {
        return;
    }

    paused = value;
    last_ns = SDL_GetTicksNS();

    if (paused) {
        voices->stop();

        if (game->audio != nullptr) {
            music.stop(*game->audio);
        }

        return;
    }

    const bool resume_voices_now = resume_on_unpause;
    resume_on_unpause = false;

    if (state == status::Ready && !ended) {
        start_music();

        // A derivation still in flight brings its own voices back, and resuming
        // here as well would play a spanning utterance twice.
        if (resume_voices_now && !derive_running && !derive_pending) {
            const std::uint64_t now = position_ms();

            voices->resume(room, now, voices_at(source->events, now));
        }
    }
}

playback::playback(core::state &game, std::string directory)
    : impl_(std::make_unique<impl>()) {
    impl_->game = &game;
    impl_->directory = std::move(directory);
    impl_->sink = std::make_shared<replay_derive_sink>();
    impl_->sink->camera = std::make_shared<std::atomic<int>>(-1);
    impl_->workers = std::make_unique<engine::core::task_pool>(2);

    impl_->voices = std::make_unique<playback_audio>(
        *impl_->workers, game.audio, impl_->directory);

    std::shared_ptr<replay_derive_sink> sink = impl_->sink;
    std::string path = impl_->directory;
    const std::uint64_t revision_seed = impl_->room.next_history_revision;

    if (!impl_->workers->submit([sink, path = std::move(path), revision_seed] {
            run_load_job(sink, path, revision_seed);
        })) {
        impl_->state = status::Failed;

        impl_->error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorOpen));
    }
}

/** Releases only the audio this recording started: its voice track and its
    music director each skip the engine when a later recording already took the
    audio over. */
playback::~playback() {
    if (impl_->game != nullptr && impl_->game->audio != nullptr) {
        impl_->music.stop(*impl_->game->audio);
    }

    impl_->workers.reset();
}

void playback::update() { impl_->update(); }

playback::status playback::state() const { return impl_->state; }

const std::string &playback::error() const { return impl_->error; }

const std::string &playback::directory() const { return impl_->directory; }

bool playback::busy() const { return impl_->busy(); }

play::room &playback::room() { return impl_->room; }

double playback::position() const { return impl_->position; }

double playback::duration() const {
    return static_cast<double>(impl_->duration_ms) / 1000.0;
}

std::vector<std::uint64_t> playback::utterance_times_ms() const {
    std::vector<std::uint64_t> times;

    if (impl_->source == nullptr) {
        return times;
    }

    for (const event &entry : impl_->source->events) {
        if (entry.kind == event_kind::Chat && !entry.chat.text.empty()) {
            times.push_back(entry.time_ms);
        }
    }

    return times;
}

bool playback::paused() const { return impl_->paused; }

void playback::set_paused(bool value) { impl_->set_paused(value); }

void playback::toggle_paused() { impl_->set_paused(!impl_->paused); }

void playback::seek(double seconds) { impl_->seek_to(seconds); }

int playback::camera_scene() const { return impl_->camera_scene; }

void playback::set_camera_scene(int scene) { impl_->set_camera(scene); }

bool playback::voice_active() const { return impl_->voice_active(); }

std::uint64_t playback::dialog_time_ms() const {
    return impl_->cursor.dialog_time_ms;
}

const std::string &playback::room_label() const { return impl_->label; }

bool playback::observer_mode() const { return true; }

bool playback::can_speak() const { return false; }

std::uint32_t playback::cooldown_remaining(std::uint64_t) const { return 0; }

void playback::submit_chat(std::string_view, data::tts_tone) {}

void playback::submit_move(int scene) { impl_->set_camera(scene); }

void playback::submit_stand(std::uint32_t) {}

void playback::submit_expression(std::uint32_t) {}

void playback::submit_teleport(std::uint32_t target) {
    const play::player *member = impl_->room.player_by_id(target);

    if (member != nullptr && member->info.scene >= 0) {
        impl_->set_camera(member->info.scene);
    }
}

bool playback::admin_available() const { return false; }

void playback::submit_admin_login(std::string_view) {}

void playback::submit_kick(std::uint32_t) {}

bool playback::history_voice_available(std::uint32_t utterance) const {
    return impl_->voices->history_available(utterance);
}

void playback::play_history_voice(std::uint32_t utterance) {
    impl_->voices->play_history(utterance);
}

void playback::stop_history_voice() { impl_->voices->stop_history(); }

bool playback::history_voice_playing() const {
    return impl_->voices->history_playing();
}

} // namespace manotete::game::recording
