#include "manotete/game/recording/playback.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback_audio.h"
#include "manotete/game/recording/playback_derive.h"
#include "manotete/game/recording/replay_state.h"

namespace manotete::game::recording {
namespace {
/// Longest frame delta playback accepts; a stall resumes instead of skipping.
constexpr double max_frame_delta_seconds = 0.25;
} // namespace

struct playback::impl {
    explicit impl(play::music_arbitrator &arbitrator) : music(arbitrator) {}

    core::game *game = nullptr;
    std::string directory;
    std::string label;

    /// Keeps the library from pruning or trashing what is being watched, on
    /// this machine and on every other one that shares the folder.
    activity_claim claim;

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
    std::optional<int> camera_scene;

    double position = 0.0;

    /// The playhead the current room still reflects, so a failed seek can fall
    /// back to it instead of leaving the room and the position disagreeing.
    double consistent_position = 0.0;

    bool paused = false;
    bool ended = false;
    bool resume_on_unpause = false;
    std::uint64_t last_ns = 0;

    std::uint64_t request_serial = 0;
    bool derive_running = false;
    bool derive_pending = false;
    std::uint64_t requested_time = 0;
    std::optional<int> requested_camera;

    play::music_director music;
    bool legacy_music = false;

    /// The music selection the director was last reconciled with, so the
    /// per-frame update only reaches it when the recording's ordinal, the
    /// watched scene or the audible track actually changed.
    std::uint32_t synced_music_index = net::no_music_index;

    std::optional<int> synced_music_scene;
    bool music_sync_valid = false;

    /// A reconciliation the transition cover deferred; it runs as soon as the
    /// cover lifts so a track stopped by the outgoing screen comes back.
    bool music_sync_deferred = false;

    bool music_playing_last = false;

    [[nodiscard]] std::uint64_t position_ms() const;

    void update();
    void accept_derive(replay_derive_result &result);
    void accept_initial(replay_derive_result &result);

    void adopt_room(replay_derive_result &result, std::uint64_t playhead_ms,
                    bool initial);

    void request_derive(std::uint64_t time_ms);
    void pump_derive();
    void apply_listener();
    void sync_music(std::uint32_t index, bool forced);
    void prefetch_assets();
    void seek_to(double seconds);
    void set_camera(std::optional<int> scene);
    void set_paused(bool value);
};

std::uint64_t playback::impl::position_ms() const {
    return static_cast<std::uint64_t>(position * 1000.0);
}

void playback::impl::update() {
    const std::uint64_t now = SDL_GetTicksNS();
    std::deque<std::shared_ptr<replay_derive_result>> results;

    {
        const std::scoped_lock lock(sink->mutex);
        results.swap(sink->results);
    }

    // Reap first, so the two derivation workers always find a free slot.
    while (workers->poll()) {
    }

    // A paused replay keeps its claim: the recording is still in use, and the
    // sweep must not move the files out from under the window showing them.
    if (activity_ops::activity_beat_due(claim, SDL_GetTicks())) {
        auto beat = std::make_shared<activity_claim>(claim);

        workers->submit({
            .work = [beat]() noexcept { write_activity_lock(*beat); },
            .discard = {},
        });
    }

    for (const std::shared_ptr<replay_derive_result> &result : results) {
        accept_derive(*result);
    }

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

    std::uint64_t target = duration_ms;

    if (!ended) {
        position += delta;

        const double recording = static_cast<double>(duration_ms) / 1000.0;

        if (position >= recording) {
            position = recording;
            ended = true;
        }

        target = position_ms() > duration_ms ? duration_ms : position_ms();

        replay_state::apply_events_up_to(room, *source, target, cursor);
        consistent_position = position;
        sync_music(room.global_music_index, false);
    }

    voices->update(room, target);

    play::room::update_sprite_targets(room);
    play::room::update_animations(room, static_cast<float>(delta));
}

/// Adopts the recording that just finished loading: the playhead starts at the
/// very beginning with the listener, the prefetch and the voices armed.
/// @param result Result value propagated to the caller.
/// @throws std::bad_alloc when allocating, formatting or logging.
void playback::impl::accept_initial(replay_derive_result &result) {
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
    legacy_music = !has_music_events(*source);
    position = 0.0;
    consistent_position = 0.0;
    ended = false;
    last_ns = SDL_GetTicksNS();
    state = status::Ready;

    adopt_room(result, 0, true);
}

/// Adopts a room derived at `playhead_ms`: the moved playhead snaps every
/// sprite to its target, so a jump never animates the crossing.
/// @param result Result value propagated to the caller.
/// @param playhead_ms Count or index used by playhead ms.
/// @param initial True to enable initial; false to leave it off.
void playback::impl::adopt_room(replay_derive_result &result,
                                std::uint64_t playhead_ms, bool initial) {
    room = std::move(result.room);
    room.voice_synthesis = meta.voice_synthesis;
    cursor = result.cursor;
    camera_scene = room.listener_scene;

    if (initial) {
        apply_listener();
        prefetch_assets();
    }

    play::room::update_sprite_targets(room);

    for (play::player &member : room.players) {
        member.alpha = member.target_alpha;
        member.x = member.target_x;
        member.x_velocity = 0.0F;
        member.expression_fade = 1.0F;
        member.previous_expression.reset();
    }

    if (initial) {
        voices->attach(source);
    }

    if (!paused) {
        sync_music(room.global_music_index, true);
        voices->resume(room, playhead_ms, result.voices);
    } else {
        resume_on_unpause = true;
    }
}

void playback::impl::accept_derive(replay_derive_result &result) {
    if (result.initial) {
        accept_initial(result);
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

    result.room.notice_generation =
        std::max(room.notice_generation, result.room.notice_generation);

    adopt_room(result, result.time_ms, false);

    pump_derive();
}

void playback::impl::request_derive(std::uint64_t time_ms) {
    requested_time = time_ms;
    requested_camera = camera_scene;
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

    derive_request request;
    request.serial = request_serial;
    request.camera_scene = requested_camera;
    request.voice_synthesis = meta.voice_synthesis;
    request.position.time_ms = requested_time;
    request.position.history_revision_seed = room.next_history_revision;

    const bool submitted = workers->submit({
        .work =
            [target_sink = sink, target_source = source, request] {
                run_derive_job(target_sink, target_source, request);
            },
        .discard = {},
    });

    if (!submitted) {
        derive_running = false;
        derive_pending = true;
    }
}

void playback::impl::apply_listener() {
    if (game->audio() == nullptr) {
        return;
    }

    if (camera_scene.has_value() &&
        static_cast<std::size_t>(*camera_scene) < room.map.scenes.size()) {
        const play::scene &entry =
            room.map.scenes.at(static_cast<std::size_t>(*camera_scene));

        const std::uint64_t context = play::pack_voice_context(
            {.scene = camera_scene, .indoor_echo = entry.indoor_echo});

        const engine::media::voice_listener listener = {
            .position = entry.position,
            .yaw = entry.yaw,
            .context = context,
        };

        game->audio()->set_listener(listener);

        return;
    }

    const std::array<float, 3> origin{};

    const engine::media::voice_listener listener = {
        .position = origin,
        .context = play::pack_voice_context(
            {.scene = std::nullopt, .indoor_echo = false}),
    };

    game->audio()->set_listener(listener);
}

/// Reconciles the audible track with the recording. A `forced` call skips the
/// change detection, which is what a seek, a camera switch or an adopted room
/// needs; the per-frame call only reaches the director on a real change.
/// @param index Zero-based index into the surrounding list.
/// @param forced True to enable forced; false to leave it off.
void playback::impl::sync_music(std::uint32_t index, bool forced) {
    if (game->audio() == nullptr) {
        return;
    }

    // The screen this playback replaces stops every track when the transition
    // commits, so music started while the screen is still covered would be cut
    // and never come back until the next instruction; it starts once entered.
    if (game->screens().transition_pending()) {
        music_playing_last = game->audio()->music_active();
        music_sync_deferred = true;
        return;
    }

    const bool active = game->audio()->music_active();
    const bool music_ended = music_playing_last && !active;

    music_playing_last = active;

    if (!forced && !music_sync_deferred && music_sync_valid &&
        index == synced_music_index && camera_scene == synced_music_scene &&
        !music_ended) {
        return;
    }

    music_sync_deferred = false;
    music_sync_valid = true;
    synced_music_index = index;
    synced_music_scene = camera_scene;

    const std::uint32_t wanted = legacy_music ? net::no_music_index : index;

    music.update(room.map, camera_scene, *game->audio(), wanted, legacy_music);

    music_playing_last = game->audio()->music_active();
}

void playback::impl::prefetch_assets() {
    if (game->assets() == nullptr) {
        return;
    }

    if (!room.map.thumbnail.empty()) {
        game->assets()->prefetch(room.map.thumbnail);
    }

    for (const play::scene &entry : room.map.scenes) {
        if (!entry.image.empty()) {
            game->assets()->prefetch(entry.image);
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
                    game->assets()->prefetch(item.path);
                }
            }
        }

        // The item card fades in right after its event is applied, so its
        // picture must be in VRAM before the first frame that draws it.
        for (const auto &hash : source->available_item_images) {
            game->assets()->prefetch(
                definition::asset_path(directory, item::image_rel(hash)));
        }
    }
}

void playback::impl::seek_to(double seconds) {
    if (state != status::Ready || source == nullptr) {
        return;
    }

    const std::uint64_t target =
        seek_time_ms({.seconds = seconds, .duration_ms = duration_ms});

    position = static_cast<double>(target) / 1000.0;
    ended = false;

    sync_music(music_index_at(*source, target), true);

    voices->stop();
    request_derive(target);
}

void playback::impl::set_camera(std::optional<int> scene) {
    if (state != status::Ready || source == nullptr) {
        if (state == status::Loading && sink->camera != nullptr &&
            scene.has_value()) {
            sink->camera->store(*scene);
        }

        return;
    }

    if (!scene.has_value() ||
        std::cmp_greater_equal(*scene, room.map.scenes.size()) ||
        scene == camera_scene) {
        return;
    }

    camera_scene = scene;
    room.listener_scene = scene;
    apply_listener();

    sync_music(music_index_at(*source, position_ms()), true);

    voices->stop();
    request_derive(position_ms());
}

void playback::impl::set_paused(bool value) {
    if (paused == value) {
        return;
    }

    paused = value;
    last_ns = SDL_GetTicksNS();

    if (paused) {
        voices->stop();

        if (game->audio() != nullptr) {
            music.stop(*game->audio());
        }

        return;
    }

    const bool resume_voices_now = resume_on_unpause;
    resume_on_unpause = false;

    if (state == status::Ready && !ended) {
        sync_music(room.global_music_index, true);

        // A derivation still in flight brings its own voices back, and resuming
        // here as well would play a spanning utterance twice.
        if (resume_voices_now && !derive_running && !derive_pending) {
            const std::uint64_t now = position_ms();
            voices->resume(room, now, voices_at(source->events, now));
        }
    }
}

playback::playback(core::game &game, std::string directory)
    : impl_(std::make_unique<impl>(*game.music_arbitrator())) {
    impl_->game = &game;
    impl_->directory = std::move(directory);
    impl_->sink = std::make_shared<replay_derive_sink>();
    impl_->sink->camera = std::make_shared<std::atomic<int>>(camera_scene_none);
    impl_->workers = std::make_unique<engine::core::task_pool>(2);

    impl_->claim = take_activity_claim(impl_->directory, SDL_GetTicks());

    auto opening = std::make_shared<activity_claim>(impl_->claim);

    impl_->workers->submit({
        .work = [opening]() noexcept { write_activity_lock(*opening); },
        .discard = {},
    });

    impl_->voices = std::make_unique<playback_audio>(
        *impl_->workers, game.audio(), impl_->directory);

    if (!impl_->workers->submit({
            .work =
                [sink = impl_->sink, path = impl_->directory,
                 revision_seed = impl_->room.next_history_revision] {
                    run_load_job(sink, path, revision_seed);
                },
            .discard = {},
        })) {
        impl_->state = status::Failed;

        impl_->error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorOpen));
    }
}

/// Releases only the audio this recording started: its voice track and its
/// music director each skip the engine when a later recording already took the
/// audio over.
/// @throws std::bad_alloc when allocating state or buffers.
playback::~playback() {
    try {
        if (impl_->game != nullptr && impl_->game->audio() != nullptr) {
            impl_->music.stop(*impl_->game->audio());
        }

        // Queued ahead of the join below so the lock is certainly gone once
        // this playback stops existing, which lets a sweep take the
        // recording.
        auto release = std::make_shared<activity_claim>(impl_->claim);

        impl_->workers->submit({
            .work = [release]() noexcept { drop_activity_lock(*release); },
            .discard = {},
        });

        impl_->workers.reset();
    } catch (const std::exception &error) {
        // A release the queue could not carry leaves a lock that its staleness
        // window removes on its own; a teardown never trades place with an
        // escaping exception.
        static_cast<void>(error);
    }
}

void playback::update() { impl_->update(); }

playback::status playback::state() const { return impl_->state; }

const std::string &playback::error() const { return impl_->error; }

const std::string &playback::directory() const { return impl_->directory; }

bool playback::busy() const {
    return impl_->state == status::Loading || impl_->derive_running ||
           impl_->derive_pending || impl_->voices->busy();
}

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

std::optional<int> playback::camera_scene() const {
    return impl_->camera_scene;
}

void playback::set_camera_scene(std::optional<int> scene) {
    impl_->set_camera(scene);
}

bool playback::voice_active() const {
    return impl_->voices->active(impl_->position_ms());
}

std::uint64_t playback::dialog_time_ms() const {
    return impl_->cursor.dialog_time_ms;
}

const std::string &playback::room_label() const { return impl_->label; }

void playback::submit_move(int scene) { impl_->set_camera(scene); }

void playback::submit_teleport(std::uint32_t target) {
    const play::player *member = impl_->room.player_by_id(target);

    if (member != nullptr && member->info.scene >= 0) {
        impl_->set_camera(member->info.scene);
    }
}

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

std::string playback::item_image_path(
    const std::array<std::uint8_t, item::hash_size> &hash) const {
    if (impl_->source == nullptr ||
        std::ranges::find(impl_->source->available_item_images, hash) ==
            impl_->source->available_item_images.end()) {
        return {};
    }

    return definition::asset_path(impl_->directory, item::image_rel(hash));
}
} // namespace manotete::game::recording
