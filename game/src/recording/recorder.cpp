#include "mano/game/recording/recorder.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/core/task.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/file.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/net/session.h"
#include "mano/game/play/room.h"
#include "mano/game/recording/definition.h"
#include "mano/game/recording/event.h"
#include "mano/game/recording/journal.h"
#include "mano/game/recording/manifest.h"
#include "mano/game/recording/paths.h"

#include "recorder_assets.h"

namespace mano::game::recording {

namespace {

namespace file = engine::platform::file;
namespace keys = engine::i18n::key;

using recorder_detail::asset_copy;
using recorder_detail::build_character_assets;
using recorder_detail::build_map_assets;
using recorder_detail::character_assets;
using recorder_detail::copy_asset;
using recorder_detail::initial_room_state;
using recorder_detail::localized;
using recorder_detail::map_assets;

constexpr std::size_t worker_count = 2;
constexpr std::size_t max_pending_events = 256;
constexpr std::size_t max_pending_bytes = 64u * 1024u;

/** The destructor cannot wait forever for a worker that is still copying, so a
    shutdown that takes this long leaves the directory to the recovery pass. */
constexpr std::chrono::seconds shutdown_wait(30);

std::int64_t wall_clock_ms() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();

    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

/** One encoded event line waiting for the journal flush, with the timestamp the
    journal keeps it sorted by. */
struct pending_event {
    std::uint64_t time_ms = 0;
    std::string line;
};

/** A finished worker job the main thread still has to collect. */
struct worker_result {
    enum class kind { Flush, Voice };

    kind type = kind::Flush;
    bool ok = false;

    /** Completion time that keeps the journal monotonic; the voice clip itself
        keeps its own first-chunk time in the event. */
    std::uint64_t time_ms = 0;

    voice_event voice;
};

/** One voice utterance being assembled from streamed chunks. */
struct voice_assembly {
    std::vector<std::int16_t> samples;
    std::uint32_t sample_rate = 0;
    std::int32_t scene = -1;
    std::uint64_t start_ms = 0;
    bool started = false;
};

/** One assembled utterance handed to the encoder on a worker. */
struct voice_job {
    std::vector<std::int16_t> samples;
    std::uint32_t speaker = 0;
    std::int32_t scene = -1;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::uint64_t start_ms = 0;
    std::string file;
};

/** Marks one submitted worker job as complete, so the final task can wait for
    every copy and encode queued before it. */
struct completion_mark {
    std::mutex *mutex = nullptr;
    std::condition_variable *condition = nullptr;
    std::atomic<std::size_t> *completed = nullptr;

    ~completion_mark() {
        {
            const std::lock_guard<std::mutex> lock(*mutex);
            completed->fetch_add(1, std::memory_order_release);
        }

        condition->notify_all();
    }
};

} // namespace

struct recorder::impl {
    impl(core::state &game, net::session &session_data)
        : session(&session_data),
          workers(std::make_unique<engine::core::task_pool>(
              static_cast<int>(worker_count))) {
        start_ticks = SDL_GetTicks();
        last_flush_ticks = start_ticks;

        const std::int64_t wall_ms = wall_clock_ms();
        const std::string root = recordings_root(game.data->user_dir());

        const std::string name = unique_recording_name(
            root, recording_name(session_data.room_name, session_data.map_name,
                                 wall_ms));

        recording_directory = file::join(root, name);
        events_path = file::join(recording_directory, events_name);

        if (!file::make_dir(recording_directory)) {
            report_failure(localized(keys::errFileOperation));
        }

        file::make_dir(file::join(recording_directory, assets_name));
        file::make_dir(file::join(recording_directory, voices_name));

        meta = manifest{};
        meta.format_version = format_version;
        meta.protocol_version = static_cast<int>(net::protocol_version);
        meta.name = name;
        meta.room_name = session_data.room_name;
        meta.start_ms = wall_ms;
        meta.voice_synthesis = session_data.voice_synthesis;

        std::string error;

        const map_assets recorded_map = build_map_assets(session_data);

        meta.map_id = recorded_map.definition.id;
        meta.map_name = recorded_map.definition.name;
        meta.thumbnail = recorded_map.definition.thumbnail;

        if (!write_map_definition(recording_directory, recorded_map.definition,
                                  error)) {
            report_failure(error.empty() ? localized(keys::packageErrorSave)
                                         : std::move(error));
        }

        if (!append_events(events_path, {})) {
            report_failure(localized(keys::errSaveFailed));
        }

        if (!write_manifest(recording_directory, meta, error)) {
            report_failure(error.empty() ? localized(keys::packageErrorSave)
                                         : std::move(error));
        }

        queue_assets(recorded_map.copies);

        for (const play::player &member : session_data.players) {
            record_character(member);
        }

        seed_room();
        seed_music();
    }

    /** Replays start from the room as it was when recording began; the
        broadcast that produced that state arrived before the recorder existed,
        so the roster known at entry is stored as the first snapshot. It carries
        no event time, keeping the duration of an otherwise silent session at
        its real length. */
    void seed_room() {
        if (session == nullptr) {
            return;
        }

        event value;
        value.time_ms = 0;
        value.kind = event_kind::Room;
        value.room.state = initial_room_state(*session);
        push_event(value.time_ms, encode_event(value));
    }

    /** The ordinal known when the play screen opened is the one a replay must
        use before the first broadcast change arrives. */
    void seed_music() {
        if (session == nullptr ||
            session->global_music_index == net::no_music_index) {
            return;
        }

        event value;
        value.time_ms = 0;
        value.kind = event_kind::Music;
        value.music.index = session->global_music_index;
        push_event(value.time_ms, encode_event(value));
        music_seen = true;
        last_music_index = value.music.index;
    }

    void capture_room(const net::message_room_state &state) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = next_time(SDL_GetTicks() - start_ticks);
        value.kind = event_kind::Room;
        value.room.state = state;
        push_event(value.time_ms, encode_event(value));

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
        value.time_ms = next_time(SDL_GetTicks() - start_ticks);
        value.kind = event_kind::Chat;
        value.chat.speaker = chat.speaker;
        value.chat.scene = scene;

        value.chat.text =
            std::string(net::wire_text(chat.text, net::chat_capacity));

        push_event(value.time_ms, encode_event(value));
    }

    void capture_voice(const net::message_voice &message,
                       const std::int16_t *samples, std::size_t frame_count) {
        if (finishing_flag.load(std::memory_order_acquire) ||
            message.speaker == 0) {
            return;
        }

        const std::uint64_t key =
            (static_cast<std::uint64_t>(message.speaker) << 32) |
            static_cast<std::uint64_t>(message.utterance);

        const bool last = (message.flags & net::voice_flag_last) != 0;
        auto found = voice_assemblies.find(key);

        if (frame_count > 0) {
            if (samples == nullptr || message.sample_rate == 0) {
                return;
            }

            if (found == voice_assemblies.end()) {
                voice_assembly fresh;
                fresh.scene = message.scene;
                found = voice_assemblies.emplace(key, std::move(fresh)).first;
            }

            voice_assembly &assembly = found->second;

            if (!assembly.started) {
                assembly.started = true;
                assembly.start_ms = SDL_GetTicks() - start_ticks;
                assembly.sample_rate = message.sample_rate;
            }

            assembly.samples.insert(assembly.samples.end(), samples,
                                    samples + frame_count);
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
        job->file = std::to_string(voice_counter++) + ".mp3";

        submit_job([this, job]() { run_voice(*job); });
    }

    void capture_voice_status(const net::message_voice_status &message) {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        event value;
        value.time_ms = next_time(SDL_GetTicks() - start_ticks);
        value.kind = event_kind::VoiceStatus;
        value.status.speaker = message.speaker;
        value.status.scene = message.scene;
        value.status.phase = message.phase;
        push_event(value.time_ms, encode_event(value));
    }

    void capture_music(std::uint32_t index) {
        if (finishing_flag.load(std::memory_order_acquire) ||
            index == net::no_music_index ||
            (music_seen && last_music_index == index)) {
            return;
        }

        event value;
        value.time_ms = next_time(SDL_GetTicks() - start_ticks);
        value.kind = event_kind::Music;
        value.music.index = index;
        push_event(value.time_ms, encode_event(value));

        music_seen = true;
        last_music_index = index;
    }

    void update() {
        if (finishing_flag.load(std::memory_order_acquire)) {
            return;
        }

        while (workers->poll()) {
        }

        drain_results();

        if (flush_in_flight || pending.empty()) {
            return;
        }

        const bool due = SDL_GetTicks() - last_flush_ticks >= flush_interval_ms;

        const bool full = pending.size() >= max_pending_events ||
                          pending_bytes >= max_pending_bytes;

        if (due || full) {
            request_flush();
        }
    }

    void finish() {
        if (finishing_flag.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        const std::uint64_t now_ticks = SDL_GetTicks();
        const std::int64_t end_ms = wall_clock_ms();

        auto lines =
            std::make_shared<std::vector<pending_event>>(std::move(pending));

        pending.clear();
        pending_bytes = 0;

        const std::size_t target = jobs_submitted;

        const bool submitted =
            submit_job([this, lines, target, end_ms, now_ticks]() {
                run_final(*lines, target, end_ms, now_ticks);
            });

        if (!submitted) {
            report_failure(localized(keys::errSaveFailed));
            finished_flag.store(true, std::memory_order_release);
            wait_condition.notify_all();
        }
    }

    void shutdown() {
        if (finished_flag.load(std::memory_order_acquire)) {
            return;
        }

        finish();

        std::unique_lock<std::mutex> lock(wait_mutex);

        wait_condition.wait_for(lock, shutdown_wait, [this]() {
            return finished_flag.load(std::memory_order_acquire);
        });
    }

    bool finished() const {
        return finished_flag.load(std::memory_order_acquire);
    }

    bool failed() const { return failed_flag.load(std::memory_order_acquire); }

    const std::string &directory() const { return recording_directory; }

    const std::string &error() const { return failure_text; }

    net::session *session = nullptr;
    std::string recording_directory;
    std::string events_path;
    manifest meta;
    std::uint64_t start_ticks = 0;
    std::uint64_t last_event_time = 0;
    std::uint64_t last_flush_ticks = 0;
    bool has_events = false;
    bool music_seen = false;
    std::uint32_t last_music_index = net::no_music_index;
    bool flush_in_flight = false;
    std::uint32_t voice_counter = 0;
    std::vector<pending_event> pending;
    std::size_t pending_bytes = 0;
    std::unordered_map<std::uint64_t, voice_assembly> voice_assemblies;
    std::unordered_set<std::string> recorded_characters;
    std::deque<worker_result> worker_results;
    std::mutex worker_results_mutex;
    std::string failure_text;
    std::mutex failure_mutex;
    std::atomic<bool> finishing_flag{false};
    std::atomic<bool> finished_flag{false};
    std::atomic<bool> failed_flag{false};
    std::size_t jobs_submitted = 0;
    std::atomic<std::size_t> jobs_completed{0};
    std::mutex wait_mutex;
    std::condition_variable wait_condition;

    /** Declared last so it is destroyed first: the pool joins its workers while
        every other member they touch is still alive. */
    std::unique_ptr<engine::core::task_pool> workers;

    bool submit_job(std::function<void()> work) {
        if (workers == nullptr) {
            return false;
        }

        ++jobs_submitted;

        const bool submitted =
            workers->submit([this, work = std::move(work)]() mutable {
                const completion_mark mark{&wait_mutex, &wait_condition,
                                           &jobs_completed};

                work();
            });

        if (!submitted) {
            --jobs_submitted;
            return false;
        }

        return true;
    }

    void report_failure(std::string reason) {
        {
            const std::lock_guard<std::mutex> lock(failure_mutex);

            if (failed_flag.load(std::memory_order_relaxed)) {
                return;
            }

            failed_flag.store(true, std::memory_order_release);
            failure_text = reason;
        }

        engine::core::log_error(keys::logRecordingFailed, reason.c_str());
    }

    std::uint64_t next_time(std::uint64_t time) {
        if (has_events && time < last_event_time) {
            time = last_event_time;
        }

        has_events = true;
        last_event_time = time;
        return time;
    }

    void push_event(std::uint64_t time, std::string line) {
        pending_bytes += line.size();
        pending.push_back(pending_event{time, std::move(line)});

        if (pending.size() >= max_pending_events ||
            pending_bytes >= max_pending_bytes) {
            request_flush();
        }
    }

    void record_character(const play::player &member) {
        if (session == nullptr || !member.character.loaded ||
            member.character.id.empty()) {
            return;
        }

        if (!recorded_characters.insert(member.character.id).second) {
            return;
        }

        const character_assets assets = build_character_assets(
            *session, member.character, member.info.resource_owner);

        std::string error;

        if (!append_character_definition(recording_directory, assets.definition,
                                         error)) {
            report_failure(error.empty() ? localized(keys::packageErrorSave)
                                         : std::move(error));
        }

        queue_assets(assets.copies);
    }

    void queue_assets(const std::vector<asset_copy> &copies) {
        for (const asset_copy &copy : copies) {
            const std::string directory = recording_directory;

            submit_job([directory, copy]() { copy_asset(directory, copy); });
        }
    }

    void request_flush() {
        if (flush_in_flight || pending.empty()) {
            return;
        }

        flush_in_flight = true;

        auto snapshot =
            std::make_shared<std::vector<pending_event>>(std::move(pending));

        pending.clear();
        pending_bytes = 0;

        const std::string path = events_path;

        const bool submitted = submit_job([this, snapshot, path]() {
            std::vector<std::string> encoded;
            encoded.reserve(snapshot->size());

            for (pending_event &line : *snapshot) {
                encoded.push_back(std::move(line.line));
            }

            worker_result result;
            result.type = worker_result::kind::Flush;
            result.ok = append_events(path, encoded);
            push_result(std::move(result));
        });

        if (submitted) {
            return;
        }

        pending = std::move(*snapshot);
        pending_bytes = 0;
        flush_in_flight = false;

        for (const pending_event &line : pending) {
            pending_bytes += line.line.size();
        }
    }

    void push_result(worker_result result) {
        const std::lock_guard<std::mutex> lock(worker_results_mutex);
        worker_results.push_back(std::move(result));
    }

    void append_voice(pending_event &line, worker_result &result) {
        event value;
        value.time_ms = next_time(result.time_ms);
        value.kind = event_kind::Voice;
        value.voice = std::move(result.voice);
        line.time_ms = value.time_ms;
        line.line = encode_event(value);
    }

    void drain_results() {
        std::deque<worker_result> collected;

        {
            const std::lock_guard<std::mutex> lock(worker_results_mutex);
            collected.swap(worker_results);
        }

        for (worker_result &result : collected) {
            if (result.type == worker_result::kind::Flush) {
                flush_in_flight = false;
                last_flush_ticks = SDL_GetTicks();

                if (!result.ok) {
                    report_failure(localized(keys::errSaveFailed));
                }

                continue;
            }

            pending_event line;
            append_voice(line, result);
            pending_bytes += line.line.size();
            pending.push_back(std::move(line));

            if (pending.size() >= max_pending_events ||
                pending_bytes >= max_pending_bytes) {
                request_flush();
            }
        }
    }

    void drain_results_into(std::vector<pending_event> &lines) {
        std::deque<worker_result> collected;

        {
            const std::lock_guard<std::mutex> lock(worker_results_mutex);
            collected.swap(worker_results);
        }

        for (worker_result &result : collected) {
            if (result.type == worker_result::kind::Flush) {
                if (!result.ok) {
                    report_failure(localized(keys::errSaveFailed));
                }

                continue;
            }

            pending_event line;
            append_voice(line, result);
            lines.push_back(std::move(line));
        }
    }

    void run_voice(const voice_job &job) {
        const std::string path = voice_path(recording_directory, job.file);

        try {
            const engine::media::clip decoded = engine::media::from_pcm16(
                job.samples.data(), job.samples.size(),
                static_cast<int>(job.sample_rate));

            engine::media::encode_mp3(path, decoded.samples.data(),
                                      decoded.frame_count(),
                                      decoded.sample_rate);

            worker_result result;
            result.type = worker_result::kind::Voice;
            result.time_ms = SDL_GetTicks() - start_ticks;
            result.voice.speaker = job.speaker;
            result.voice.scene = job.scene;
            result.voice.utterance = job.utterance;
            result.voice.start_ms = job.start_ms;

            result.voice.duration_ms =
                static_cast<std::uint64_t>(job.samples.size()) * 1000u /
                job.sample_rate;

            result.voice.file = job.file;
            push_result(std::move(result));
        } catch (const std::exception &error) {
            engine::core::log_warning(keys::logFileWriteFailed, path.c_str(),
                                      error.what());
        }
    }

    void run_final(std::vector<pending_event> &lines, std::size_t target,
                   std::int64_t end_ms, std::uint64_t now_ticks) {
        try {
            {
                std::unique_lock<std::mutex> lock(wait_mutex);

                wait_condition.wait(lock, [this, target]() {
                    return jobs_completed.load(std::memory_order_acquire) >=
                           target;
                });
            }

            drain_results_into(lines);

            if (!lines.empty()) {
                std::vector<std::string> encoded;
                encoded.reserve(lines.size());

                for (pending_event &line : lines) {
                    encoded.push_back(std::move(line.line));
                }

                if (!append_events(events_path, encoded)) {
                    report_failure(localized(keys::errSaveFailed));
                }
            }

            manifest final_meta = meta;
            final_meta.end_ms = end_ms;

            final_meta.duration_ms =
                has_events ? last_event_time : now_ticks - start_ticks;

            std::string error;

            if (!write_manifest(recording_directory, final_meta, error)) {
                report_failure(error.empty() ? localized(keys::packageErrorSave)
                                             : std::move(error));
            }

            const std::string marker =
                file::join(recording_directory, done_name);

            if (!file::write(marker, "", 0)) {
                report_failure(localized(keys::errSaveFailed));
            }

            if (!failed_flag.load(std::memory_order_acquire)) {
                engine::core::log_info(keys::logRecordingSaved,
                                       recording_directory.c_str());
            }
        } catch (const std::exception &error) {
            report_failure(error.what());
        } catch (...) {
            report_failure(localized(keys::logUnexpectedErrorUnknown));
        }

        finished_flag.store(true, std::memory_order_release);
        wait_condition.notify_all();
    }
};

recorder::recorder(core::state &game, net::session &session)
    : impl_(std::make_unique<impl>(game, session)) {}

recorder::~recorder() { impl_->shutdown(); }

void recorder::capture_room(const net::message_room_state &state) {
    impl_->capture_room(state);
}

void recorder::capture_chat(const net::message_chat &chat, std::int32_t scene) {
    impl_->capture_chat(chat, scene);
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

void recorder::update() { impl_->update(); }
void recorder::finish() { impl_->finish(); }
bool recorder::finished() const { return impl_->finished(); }
bool recorder::failed() const { return impl_->failed(); }
const std::string &recorder::directory() const { return impl_->directory(); }
const std::string &recorder::error() const { return impl_->error(); }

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
        game.tasks->submit(
            [root, directory]() { prune_recordings(root, directory); });
    }
}

} // namespace mano::game::recording
