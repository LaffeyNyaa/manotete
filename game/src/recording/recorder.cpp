#include "manotete/game/recording/recorder.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/capture_journal.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder_assets.h"
#include "manotete/game/recording/recording_text.h"

namespace manotete::game::recording {
namespace {
namespace file = engine::platform::file;
namespace keys = engine::i18n::key;

using recorder_detail::asset_copy;
using recorder_detail::build_character_assets;
using recorder_detail::build_map_assets;
using recorder_detail::character_assets;
using recorder_detail::copy_asset;
using recorder_detail::initial_room_state;
using recorder_detail::journal_setup;
using recorder_detail::map_assets;

constexpr int worker_count = 2;

/// A shutdown that waits longer than this leaves the directory to the recovery
/// pass instead of keeping the player at a frozen window.
constexpr std::chrono::milliseconds shutdown_wait{30'000};

/// One voice utterance being assembled from streamed chunks.
struct voice_assembly {
    std::vector<std::int16_t> samples;
    std::uint32_t sample_rate = 0;
    std::optional<std::int32_t> scene;
    std::uint64_t start_ms = 0;
    bool started = false;
};

/// One assembled utterance handed to the encoder on a worker.
struct voice_job {
    std::vector<std::int16_t> samples;
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::uint64_t start_ms = 0;
    std::string file;
};

/// One copied asset waiting for a worker. Its strings sit behind the shared
/// pointer the closure captures because a closure the pool copies must not be
/// able to throw: only the worker body has a handler.
struct asset_job {
    std::string directory;
    asset_copy copy;
};

/// The library pair one background prune reads, carried the same way.
struct prune_job {
    std::string root;
    std::string keep_directory;
};
} // namespace

struct recorder::impl {
    impl(core::state &game, net::session &session_data)
        : session(&session_data), start_ticks(SDL_GetTicks()) {
        const std::int64_t wall_ms = wall_clock_ms();

        claim_directory(game, session_data, wall_ms);

        const map_assets recorded_map = record_map(session_data);

        start_journal();
        prime_assets(recorded_map);
        seed_character(session_data);
        seed_room();
        seed_music();
    }

    /// Claims the recording folder and fills in the manifest fields known
    /// before any asset is copied. Claiming the directory is the atomic step:
    /// a second window that started this same millisecond takes the next
    /// counter instead of writing into the recording made here.
    void claim_directory(core::state &game, const net::session &session_data,
                         std::int64_t wall_ms) {
        const std::string root = recordings_root(game.data->user_dir());

        const std::string base = recording_name(
            {
                .room = session_data.room_name,
                .map = session_data.map_name,
            },
            wall_ms);

        std::string name = claim_recording_directory(root, base);

        if (name.empty()) {
            // A disk that will not make a directory must still not let this
            // session write into a recording another window just claimed, so
            // the fallback carries a token rather than the next counter.
            name = base + "." + std::string(file::random_token(8));
            report_failure(localized(keys::errFileOperation));
        }

        recording_directory = file::join({.directory = root, .name = name});

        events_path =
            file::join({.directory = recording_directory, .name = events_name});

        file::make_dir_exclusive(file::join(
            {.directory = recording_directory, .name = assets_name}));

        file::make_dir_exclusive(file::join(
            {.directory = recording_directory, .name = voices_name}));

        meta = manifest{};
        meta.format_version = format_version;
        meta.protocol_version = static_cast<int>(net::protocol_version);
        meta.name = name;
        meta.room_name = session_data.room_name;
        meta.start_ms = wall_ms;
        meta.voice_synthesis = session_data.voice_synthesis;
    }

    /// Writes the map definition, the empty event journal and the manifest;
    /// the returned assets wait for the journal before their copies start.
    map_assets record_map(const net::session &session_data) {
        std::string error;

        const map_assets recorded_map = build_map_assets(session_data);

        meta.map_id = recorded_map.definition.id;
        meta.map_name = recorded_map.definition.name;
        meta.thumbnail = recorded_map.definition.thumbnail;

        if (!write_map_definition(recording_directory, recorded_map.definition,
                                  error)) {
            report_failure(error.empty() ? localized(keys::packageErrorSave)
                                         : error);
        }

        if (!append_events(events_path, {})) {
            report_failure(localized(keys::errSaveFailed));
        }

        if (!write_manifest(recording_directory, meta, error)) {
            report_failure(error.empty() ? localized(keys::packageErrorSave)
                                         : error);
        }

        return recorded_map;
    }

    /// Starts the capture journal and puts down the activity lock. The lock
    /// tells another window's sweeps that this directory is being written
    /// right now; its first beat goes out with the other startup writes, and
    /// until it lands the fresh journal timestamp is what keeps a sweep away.
    void start_journal() {
        journal_setup setup;
        setup.directory = recording_directory;
        setup.events_path = events_path;
        setup.meta = meta;
        setup.start_ticks = start_ticks;
        setup.worker_count = worker_count;

        setup.report_failure = [this](const std::string &reason) {
            report_failure(reason);
        };

        setup.failed = [this] {
            return failed_flag.load(std::memory_order_acquire);
        };

        journal = std::make_unique<recorder_detail::capture_journal>(
            std::move(setup));

        lock = take_activity_claim(recording_directory, start_ticks);

        auto opening = std::make_shared<activity_claim>(lock);

        journal->submit(
            [opening]() noexcept { write_activity_lock(*opening); });
    }

    /// Hands the map's copied assets to the workers.
    void prime_assets(const map_assets &recorded_map) const {
        queue_assets(recorded_map.copies);
    }

    /// Records every character already in the room when capture starts.
    void seed_character(const net::session &session_data) {
        for (const play::player &member : session_data.players) {
            record_character(member);
        }
    }

    /// Replays start from the room as it was when recording began; the
    /// broadcast that produced that state arrived before the recorder existed,
    /// so the roster known at entry is stored as the first snapshot. It carries
    /// no event time, keeping the duration of an otherwise silent session at
    /// its real length.
    void seed_room() const {
        if (session == nullptr) {
            return;
        }

        event value;
        value.kind = event_kind::Room;
        value.room.state = initial_room_state(*session);
        journal->push_seed(std::move(value));
    }

    /// The ordinal known when the play screen opened is the one a replay must
    /// use before the first broadcast change arrives.
    void seed_music() {
        if (session == nullptr ||
            session->global_music_index == net::no_music_index) {
            return;
        }

        event value;
        value.kind = event_kind::Music;
        value.music.index = session->global_music_index;

        const std::uint32_t index = value.music.index;
        journal->push_seed(std::move(value));

        music_seen = true;
        last_music_index = index;
    }

    void capture_room(const net::message_room_state &state) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::Room;
        value.room.state = state;
        journal->push(std::move(value));

        if (session == nullptr) {
            return;
        }

        for (const play::player &member : session->players) {
            record_character(member);
        }
    }

    void capture_chat(const net::message_chat &chat, std::int32_t scene) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::Chat;
        value.chat.speaker = chat.speaker;

        // The wire message carries -1 for an unknown scene.
        if (scene >= 0) {
            value.chat.scene = scene;
        }

        value.chat.utterance = chat.utterance;
        value.chat.preset_voiced = chat.preset_voiced != 0;

        value.chat.text = std::string(net::wire_text(chat.text));

        journal->push(std::move(value));
    }

    /// A broadcast has no speaker and no scene of its own, so the event keeps
    /// the chat defaults `speaker = 0` and an absent scene, which the journal
    /// writes as its contract -1, and only fills the text.
    void capture_broadcast(const net::message_broadcast &broadcast) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::Chat;

        value.chat.text = std::string(net::wire_text(broadcast.text));

        journal->push(std::move(value));
    }

    void capture_voice(const net::message_voice &message,
                       const std::int16_t *samples, std::size_t frame_count) {
        if (finishing_flag.load(std::memory_order_acquire) ||
            message.speaker == 0) {
            return;
        }

        const std::uint64_t key =
            (static_cast<std::uint64_t>(message.speaker) << 32U) |
            static_cast<std::uint64_t>(message.utterance);

        const bool last = (message.flags & net::voice_flag_last) != 0;
        auto found = voice_assemblies.find(key);

        if (frame_count > 0) {
            if (samples == nullptr || message.sample_rate == 0) {
                return;
            }

            if (found == voice_assemblies.end()) {
                voice_assembly fresh;

                // The wire message carries -1 for an unknown scene.
                if (message.scene >= 0) {
                    fresh.scene = message.scene;
                }

                found = voice_assemblies.emplace(key, std::move(fresh)).first;
            }

            voice_assembly &assembly = found->second;

            if (!assembly.started) {
                assembly.started = true;
                assembly.start_ms = SDL_GetTicks() - start_ticks;
                assembly.sample_rate = message.sample_rate;
            }

            const std::span<const std::int16_t> incoming{samples, frame_count};

            assembly.samples.insert(assembly.samples.end(), incoming.begin(),
                                    incoming.end());
        }

        if (!last || found == voice_assemblies.end()) {
            return;
        }

        voice_assembly assembly = std::move(found->second);
        voice_assemblies.erase(found);

        if (assembly.samples.empty() || assembly.sample_rate == 0) {
            return;
        }

        auto job = std::make_shared<voice_job>();
        job->samples = std::move(assembly.samples);
        job->speaker = message.speaker;
        job->scene = assembly.scene;
        job->utterance = message.utterance;
        job->sample_rate = assembly.sample_rate;
        job->start_ms = assembly.start_ms;
        job->file = std::to_string(voice_counter++) + ".ogg";

        journal->submit([this, job] { run_voice(*job); });
    }

    void capture_voice_status(const net::message_voice_status &message) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::VoiceStatus;
        value.status.speaker = message.speaker;

        // The wire message carries -1 for an unknown scene.
        if (message.scene >= 0) {
            value.status.scene = message.scene;
        }

        value.status.phase = message.phase;
        journal->push(std::move(value));
    }

    void capture_music(std::uint32_t index) {
        if (finishing_flag.load(std::memory_order_acquire) ||
            index == net::no_music_index ||
            (music_seen && last_music_index == index)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::Music;
        value.music.index = index;
        journal->push(std::move(value));

        music_seen = true;
        last_music_index = index;
    }

    void capture_script_state(const net::message_script_state &state) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::ScriptState;
        value.script_state.active = state.active != 0;
        value.script_state.name = std::string(net::wire_text(state.name));
        value.script_state.total_lines = state.total_lines;
        journal->push(std::move(value));
    }

    void capture_script_line(const net::message_script_line &line,
                             const play::script_line &staged) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = SDL_GetTicks() - start_ticks;
        value.kind = event_kind::ScriptLine;

        script_line_event &recorded = value.script_line;
        recorded.line = line.line;
        recorded.total_lines = line.total_lines;
        recorded.utterance = line.utterance;
        recorded.voiced = line.voiced != 0;
        recorded.preset_voiced = line.preset_voiced != 0;
        recorded.echo = line.echo != 0;
        recorded.background = std::string(net::wire_text(line.background));
        recorded.name = std::string(net::wire_text(line.name));

        recorded.color = {
            line.color.at(0),
            line.color.at(1),
            line.color.at(2),
        };

        recorded.text = std::string(net::wire_text(line.text));

        const std::size_t actors =
            std::min<std::size_t>(line.actor_count, net::max_script_actors);

        for (std::size_t index = 0; index < actors; ++index) {
            const net::message_script_actor &source = line.actors.at(index);

            script_actor_event actor;
            actor.sprite = std::string(net::wire_text(source.sprite));
            actor.position = source.position;
            actor.humanoid = source.humanoid != 0;
            recorded.actors.push_back(std::move(actor));
        }

        queue_script_asset(recorded.background, staged.background);

        const std::size_t resolved = std::min(actors, staged.actors.size());

        for (std::size_t index = 0; index < resolved; ++index) {
            queue_script_asset(recorded.actors.at(index).sprite,
                               staged.actors.at(index).sprite);
        }

        journal->push(std::move(value));
    }

    /// Queues one script asset under its room-relative name, once per
    /// recording: consecutive lines often restage the same background or cast,
    /// and the package needs one copy of each file.
    void queue_script_asset(const std::string &rel, const std::string &source) {
        if (rel.empty() || source.empty() ||
            !recorded_script_assets.insert(rel).second) {
            return;
        }

        queue_assets(std::vector<asset_copy>{
            {.source = source, .rel = rel},
        });
    }

    void update() {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        const std::uint64_t now = SDL_GetTicks();

        if (activity_beat_due(lock, now)) {
            auto beat = std::make_shared<activity_claim>(lock);
            journal->submit([beat]() noexcept { write_activity_lock(*beat); });
        }

        journal->update(now);
    }

    void finish() {
        if (finishing_flag.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        journal->finish(wall_clock_ms(), std::chrono::milliseconds(
                                             SDL_GetTicks() - start_ticks));

        // Queued behind the done marker so no sweep can find the recording
        // finished while its lock is still believed.
        auto release = std::make_shared<activity_claim>(lock);

        journal->submit([release]() noexcept { drop_activity_lock(*release); });
    }

    void shutdown() {
        if (journal->finished()) {
            return;
        }

        finish();
        std::ignore = journal->wait_finished(shutdown_wait);
    }

    bool finished() const { return journal->finished(); }

    bool failed() const { return failed_flag.load(std::memory_order_acquire); }

    const std::string &directory() const { return recording_directory; }

    void report_failure(const std::string &reason) {
        {
            const std::scoped_lock failure_guard(failure_mutex);

            if (failed_flag.load(std::memory_order_relaxed)) {
                return;
            }

            failed_flag.store(true, std::memory_order_release);
        }

        engine::core::log_error(keys::logRecordingFailed, reason.c_str());
    }

    void record_character(const play::player &member) {
        if (session == nullptr || !member.character.loaded ||
            member.character.id.empty()) {
            return;
        }

        if (!recorded_characters.insert(member.character.id).second) {
            return;
        }

        character_assets assets = build_character_assets(
            *session, member.character, member.info.resource_owner);

        journal->append_character(std::move(assets.definition));
        queue_assets(assets.copies);
    }

    void queue_assets(const std::vector<asset_copy> &copies) const {
        for (const asset_copy &copy : copies) {
            auto job = std::make_shared<asset_job>();
            job->directory = recording_directory;
            job->copy = copy;

            journal->submit([job] {
                try {
                    copy_asset(job->directory, job->copy);
                } catch (const std::exception &error) {
                    engine::core::log_warning(keys::logFileWriteFailed,
                                              job->directory.c_str(),
                                              error.what());
                } catch (...) {
                    engine::core::log_warning(keys::logUnexpectedErrorUnknown);
                }
            });
        }
    }

    void run_voice(const voice_job &job) const {
        const std::string path = voice_path(recording_directory, job.file);

        try {
            const engine::media::clip decoded = engine::media::from_pcm16(
                job.samples.data(), job.samples.size(),
                static_cast<int>(job.sample_rate));

            engine::media::encode_ogg_mono(
                path,
                {
                    .samples = decoded.samples,
                    .sample_rate = decoded.sample_rate,
                },
                1U);

            recorder_detail::encoded_voice result;
            result.time_ms = SDL_GetTicks() - start_ticks;
            result.voice.speaker = job.speaker;
            result.voice.scene = job.scene;
            result.voice.utterance = job.utterance;
            result.voice.start_ms = job.start_ms;

            result.voice.duration_ms =
                static_cast<std::uint64_t>(job.samples.size()) * 1000U /
                job.sample_rate;

            result.voice.file = job.file;
            journal->push_voice(std::move(result));
        } catch (const std::exception &error) {
            engine::core::log_warning(keys::logFileWriteFailed, path.c_str(),
                                      error.what());
        }
    }

    net::session *session = nullptr;
    std::string recording_directory;
    std::string events_path;
    manifest meta;
    std::uint64_t start_ticks = 0;
    activity_claim lock;
    bool music_seen = false;
    std::uint32_t last_music_index = net::no_music_index;
    std::uint32_t voice_counter = 0;
    std::unordered_map<std::uint64_t, voice_assembly> voice_assemblies;
    std::unordered_set<std::string> recorded_characters;
    std::unordered_set<std::string> recorded_script_assets;
    std::mutex failure_mutex;
    std::atomic<bool> finishing_flag{false};
    std::atomic<bool> failed_flag{false};

    /// Declared last so it is destroyed first: its pool joins the workers while
    /// every member they reach is still alive.
    std::unique_ptr<recorder_detail::capture_journal> journal;
};

recorder::recorder(core::state &game, net::session &session)
    : impl_(std::make_unique<impl>(game, session)) {}

recorder::~recorder() {
    try {
        impl_->shutdown();
    } catch (const std::exception &error) {
        // A journal that refused its final submissions leaves locks that their
        // staleness window removes on their own; a teardown never trades place
        // with an escaping exception.
        static_cast<void>(error);
    }
}

void recorder::capture_room(const net::message_room_state &state) {
    impl_->capture_room(state);
}

void recorder::capture_chat(const net::message_chat &chat, std::int32_t scene) {
    impl_->capture_chat(chat, scene);
}

void recorder::capture_broadcast(const net::message_broadcast &broadcast) {
    impl_->capture_broadcast(broadcast);
}

void recorder::capture_voice(const net::message_voice &message,
                             const std::int16_t *samples,
                             std::size_t frame_count) {
    impl_->capture_voice(message, samples, frame_count);
}

void recorder::capture_voice_status(const net::message_voice_status &message) {
    impl_->capture_voice_status(message);
}

void recorder::capture_music(std::uint32_t index) {
    impl_->capture_music(index);
}

void recorder::capture_script_state(const net::message_script_state &state) {
    impl_->capture_script_state(state);
}

void recorder::capture_script_line(const net::message_script_line &line,
                                   const play::script_line &staged) {
    impl_->capture_script_line(line, staged);
}

void recorder::update() { impl_->update(); }
void recorder::finish() { impl_->finish(); }
bool recorder::finished() const { return impl_->finished(); }
bool recorder::failed() const { return impl_->failed(); }
const std::string &recorder::directory() const { return impl_->directory(); }

void start_recording(core::state &game) {
    if (game.recorder != nullptr || game.session == nullptr) {
        return;
    }

    if (game.session->current_stage != net::stage::Playing) {
        return;
    }

    try {
        auto created = std::make_unique<recorder>(game, *game.session);

        if (!created->failed()) {
            engine::core::log_info(keys::logRecordingStarted,
                                   created->directory().c_str());
        }

        game.recorder = std::move(created);
    } catch (const std::exception &error) {
        engine::core::log_error(keys::logRecordingFailed, error.what());
    } catch (...) {
        const std::string reason = localized(keys::logUnexpectedErrorUnknown);
        engine::core::log_error(keys::logRecordingFailed, reason.c_str());
    }
}

void finish_recording(core::state &game) {
    if (game.recorder != nullptr) {
        game.recorder->finish();
    }
}

void update_recording(core::state &game) {
    if (game.recorder == nullptr) {
        return;
    }

    game.recorder->update();

    if (!game.recorder->finished()) {
        return;
    }

    const std::string directory = game.recorder->directory();
    game.recorder.reset();

    const std::string root = recordings_root(game.data->user_dir());

    if (game.tasks != nullptr) {
        auto job = std::make_shared<prune_job>();
        job->root = root;
        job->keep_directory = directory;

        game.tasks->submit({
            .work =
                [job] {
                    try {
                        prune_recordings(job->root, job->keep_directory);
                    } catch (const std::exception &error) {
                        engine::core::log_warning(keys::logRecordingFailed,
                                                  error.what());
                    } catch (...) {
                        engine::core::log_warning(
                            keys::logUnexpectedErrorUnknown);
                    }
                },
            .discard = {},
        });
    }
}
} // namespace manotete::game::recording
