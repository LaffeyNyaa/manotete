#include "mano/game/recording/playback_audio.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/core/task.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/file.h"

#include "mano/game/play/driver.h"
#include "mano/game/play/presentation.h"
#include "mano/game/play/room.h"
#include "mano/game/recording/definition.h"
#include "mano/game/recording/event.h"
#include "mano/game/recording/replay_state.h"

namespace mano::game::recording {

namespace {

/** How far ahead of the playhead a voice is decoded, so it starts on time. */
constexpr std::uint64_t voice_preload_ms = 2000;

/** Decoded clips kept for re-playback after a seek. */
constexpr std::size_t voice_cache_limit = 8;

/** A jump shorter than this is inaudible, so the whole clip is appended and
    needs no copy. */
constexpr std::uint64_t voice_trim_threshold_ms = 50;

/** How far the playhead already is inside a voice's recorded window; the clip
    is trimmed by this much so its end stays on the recorded timeline. */
std::uint64_t voice_offset_ms(const voice_event &voice, std::uint64_t time_ms) {
    if (time_ms <= voice.start_ms) {
        return 0;
    }

    return std::min(time_ms - voice.start_ms, voice.duration_ms);
}

/** Decoded voice clips by file path; the bound keeps a replay from holding
    every utterance of a long recording in memory. */
struct replay_voice_cache {
    std::mutex mutex;

    std::deque<
        std::pair<std::string, std::shared_ptr<const engine::media::clip>>>
        entries;

    std::shared_ptr<const engine::media::clip> find(const std::string &path) {
        const std::lock_guard<std::mutex> lock(mutex);

        for (const auto &entry : entries) {
            if (entry.first == path) {
                return entry.second;
            }
        }

        return nullptr;
    }

    void insert(const std::string &path,
                std::shared_ptr<const engine::media::clip> clip) {
        const std::lock_guard<std::mutex> lock(mutex);

        for (auto &entry : entries) {
            if (entry.first == path) {
                entry.second = std::move(clip);
                return;
            }
        }

        entries.emplace_back(path, std::move(clip));

        while (entries.size() > voice_cache_limit) {
            entries.pop_front();
        }
    }
};

/** One finished voice decode. */
struct replay_voice_result {
    bool ok = false;

    /** The clip was trimmed for playback at the seek target already. */
    bool for_seek = false;

    /** This decode serves the history panel rather than the timeline. */
    bool history = false;

    std::size_t event = 0;
    std::uint64_t epoch = 0;
    std::uint32_t utterance = 0;
    std::shared_ptr<const engine::media::clip> clip;
};

/** What the workers deposit and the main thread collects. */
struct replay_voice_sink {
    std::mutex mutex;
    std::deque<std::shared_ptr<replay_voice_result>> results;
    std::shared_ptr<replay_voice_cache> cache;
};

void push_result(const std::shared_ptr<replay_voice_sink> &sink,
                 std::shared_ptr<replay_voice_result> result) {
    const std::lock_guard<std::mutex> lock(sink->mutex);
    sink->results.push_back(std::move(result));
}

/** Decodes one recorded voice; a seek result keeps only the part from the
    target on. Runs on a worker thread. */
void run_voice_job(const std::shared_ptr<replay_voice_sink> &sink,
                   std::size_t event, std::uint64_t epoch,
                   const std::string &path, bool for_seek,
                   std::uint64_t offset_ms, bool history = false,
                   std::uint32_t utterance = 0) {
    auto result = std::make_shared<replay_voice_result>();
    result->event = event;
    result->epoch = epoch;
    result->for_seek = for_seek;
    result->history = history;
    result->utterance = utterance;

    try {
        engine::media::clip decoded = engine::media::decode(path);

        if (decoded.samples.empty()) {
            engine::core::log_warning(
                engine::i18n::key::logVoiceSampleReadFailed, path.c_str());
        } else {
            auto full =
                std::make_shared<engine::media::clip>(std::move(decoded));

            std::shared_ptr<const engine::media::clip> stored = full;
            sink->cache->insert(path, std::move(stored));

            if (for_seek) {
                auto trimmed = std::make_shared<engine::media::clip>(
                    trim_voice(*full, offset_ms));

                if (!trimmed->samples.empty()) {
                    result->ok = true;
                    result->clip = std::move(trimmed);
                }
            } else {
                result->ok = true;
                result->clip = std::move(full);
            }
        }
    } catch (const std::exception &) {
        engine::core::log_warning(engine::i18n::key::logVoiceSampleReadFailed,
                                  path.c_str());
    }

    push_result(sink, std::move(result));
}

} // namespace

struct playback_audio::impl {
    engine::core::task_pool *workers = nullptr;
    engine::media::audio *audio = nullptr;
    std::string directory;

    std::shared_ptr<const replay_source> source;
    std::shared_ptr<replay_voice_sink> sink;

    /** Voice events by recorded start, so a journal line stamped when its
        encoding finished can never shift the audio off the timeline. */
    std::vector<std::size_t> schedule;

    std::size_t preload_cursor = 0;
    std::size_t start_cursor = 0;

    std::uint64_t epoch = 0;
    std::size_t seek_decodes = 0;

    std::map<std::size_t, std::shared_ptr<const engine::media::clip>> ready;
    std::map<std::size_t, bool> due;
    std::vector<std::size_t> pending;
    std::vector<std::uint64_t> voice_ends;

    void collect(const play::room &room, std::uint64_t time_ms);

    void accept(replay_voice_result &result, const play::room &room,
                std::uint64_t time_ms);

    void rebuild_schedule();

    void reset_cursors(std::uint64_t time_ms);

    std::uint64_t start_of(std::size_t event_index) const;

    void preload(const play::room &room, std::size_t event);

    void start_voice(const play::room &room, std::size_t event,
                     std::uint64_t time_ms);

    void start_clip(const play::room &room, std::size_t event_index,
                    const engine::media::clip &clip, std::uint64_t offset_ms);

    bool submit(std::size_t event, const std::string &path, bool for_seek,
                std::uint64_t offset_ms);

    void prune(std::uint64_t time_ms);

    /** The history utterance this track plays; its clip owns a separate engine
        token from the timeline's, so stopping one never touches the other. */
    play::history_voice_playback history;

    /** Recorded voice event of each utterance, so a history button reaches its
        file without scanning the journal on every click. */
    std::map<std::uint32_t, std::size_t> history_events;

    /** Invalidates a history decode still running on a worker when the player
        stops or switches the utterance. */
    std::uint64_t history_epoch = 0;

    /** Starts the history clip once its sample is known, and reports whether it
        could sound. */
    bool start_history_clip(const engine::media::clip &clip, std::uint64_t now);

    bool request_history(std::uint32_t utterance, const std::string &path);

    void accept_history(replay_voice_result &result);

    void drain_history_results();

    void advance_history(std::uint64_t now);

    void finish_history();
};

void playback_audio::impl::collect(const play::room &room,
                                   std::uint64_t time_ms) {
    std::deque<std::shared_ptr<replay_voice_result>> results;

    {
        const std::lock_guard<std::mutex> lock(sink->mutex);
        results.swap(sink->results);
    }

    for (const std::shared_ptr<replay_voice_result> &result : results) {
        accept(*result, room, time_ms);
    }
}

void playback_audio::impl::accept(replay_voice_result &result,
                                  const play::room &room,
                                  std::uint64_t time_ms) {
    if (result.history) {
        accept_history(result);
        return;
    }

    if (result.for_seek) {
        if (result.epoch != epoch) {
            return;
        }

        if (seek_decodes > 0) {
            --seek_decodes;
        }

        if (!result.ok || result.clip == nullptr || source == nullptr ||
            result.event >= source->events.size()) {
            return;
        }

        const event &value = source->events[result.event];

        if (value.kind == event_kind::Voice) {
            start_clip(room, result.event, *result.clip, 0);
        }

        return;
    }

    const auto queued = std::find(pending.begin(), pending.end(), result.event);

    if (queued != pending.end()) {
        pending.erase(queued);
    }

    if (result.epoch != epoch) {
        return;
    }

    const auto waiting = due.find(result.event);

    if (waiting == due.end()) {
        if (result.ok && result.clip != nullptr && source != nullptr &&
            result.event < source->events.size()) {
            ready[result.event] = std::move(result.clip);
        }

        return;
    }

    due.erase(waiting);

    if (!result.ok || result.clip == nullptr || source == nullptr ||
        result.event >= source->events.size()) {
        return;
    }

    const event &value = source->events[result.event];

    if (value.kind != event_kind::Voice) {
        return;
    }

    const std::uint64_t offset = voice_offset_ms(value.voice, time_ms);

    if (offset >= value.voice.duration_ms) {
        return;
    }

    start_clip(room, result.event, *result.clip, offset);
}

void playback_audio::impl::rebuild_schedule() {
    schedule.clear();
    preload_cursor = 0;
    start_cursor = 0;

    if (source == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < source->events.size(); ++index) {
        const event &value = source->events[index];

        if (value.kind == event_kind::Voice && value.voice.duration_ms != 0) {
            schedule.push_back(index);
        }
    }

    std::stable_sort(schedule.begin(), schedule.end(),
                     [this](std::size_t left, std::size_t right) {
                         return start_of(left) < start_of(right);
                     });
}

void playback_audio::impl::reset_cursors(std::uint64_t time_ms) {
    const auto first =
        std::upper_bound(schedule.begin(), schedule.end(), time_ms,
                         [this](std::uint64_t value, std::size_t index) {
                             return value < start_of(index);
                         });

    preload_cursor = static_cast<std::size_t>(first - schedule.begin());
    start_cursor = preload_cursor;
}

std::uint64_t playback_audio::impl::start_of(std::size_t event_index) const {
    return source->events[event_index].voice.start_ms;
}

void playback_audio::impl::preload(const play::room &room,
                                   std::size_t event_index) {
    if (ready.contains(event_index) || due.contains(event_index) ||
        std::find(pending.begin(), pending.end(), event_index) !=
            pending.end()) {
        return;
    }

    const voice_event &voice = source->events[event_index].voice;

    if (!play::audible(room, voice.scene, room.current_scene())) {
        return;
    }

    const std::string path = voice_path(directory, voice.file);

    if (sink->cache->find(path) != nullptr) {
        return;
    }

    submit(event_index, path, false, 0);
}

void playback_audio::impl::start_voice(const play::room &room,
                                       std::size_t event_index,
                                       std::uint64_t time_ms) {
    const voice_event &voice = source->events[event_index].voice;

    if (!play::audible(room, voice.scene, room.current_scene())) {
        return;
    }

    const std::uint64_t offset = voice_offset_ms(voice, time_ms);

    if (offset >= voice.duration_ms) {
        return;
    }

    voice_ends.push_back(voice.start_ms + voice.duration_ms);

    const auto stored = ready.find(event_index);

    if (stored != ready.end()) {
        std::shared_ptr<const engine::media::clip> clip =
            std::move(stored->second);

        ready.erase(stored);
        start_clip(room, event_index, *clip, offset);
        return;
    }

    const std::string path = voice_path(directory, voice.file);

    if (const std::shared_ptr<const engine::media::clip> cached =
            sink->cache->find(path);
        cached != nullptr) {
        start_clip(room, event_index, *cached, offset);
        return;
    }

    if (std::find(pending.begin(), pending.end(), event_index) !=
        pending.end()) {
        due[event_index] = true;
    } else if (submit(event_index, path, false, 0)) {
        due[event_index] = true;
    }
}

void playback_audio::impl::start_clip(const play::room &room,
                                      std::size_t event_index,
                                      const engine::media::clip &clip,
                                      std::uint64_t offset_ms) {
    const event &value = source->events[event_index];

    if (value.kind != event_kind::Voice) {
        return;
    }

    const voice_event &voice = value.voice;

    if (audio == nullptr) {
        return;
    }

    engine::media::clip trimmed;
    const engine::media::clip *chunk = &clip;

    if (offset_ms >= voice_trim_threshold_ms) {
        trimmed = trim_voice(clip, offset_ms);

        if (trimmed.samples.empty()) {
            return;
        }

        chunk = &trimmed;
    }

    const float *origin = nullptr;
    const std::array<float, 3> silence{};
    bool indoor_echo = false;

    if (voice.scene >= 0 &&
        static_cast<std::size_t>(voice.scene) < room.map.scenes.size()) {
        const play::scene &source_scene =
            room.map.scenes[static_cast<std::size_t>(voice.scene)];

        origin = source_scene.position.data();
        indoor_echo = source_scene.indoor_echo;
    } else {
        origin = silence.data();
    }

    audio->append_voice(voice.speaker, voice.utterance, *chunk, origin, true,
                        voice.scene, indoor_echo, this);
}

bool playback_audio::impl::submit(std::size_t event, const std::string &path,
                                  bool for_seek, std::uint64_t offset_ms) {
    const std::uint64_t current_epoch = epoch;
    std::shared_ptr<replay_voice_sink> target_sink = sink;

    const bool queued = workers->submit(
        [target_sink, event, current_epoch, path, for_seek, offset_ms] {
            run_voice_job(target_sink, event, current_epoch, path, for_seek,
                          offset_ms);
        });

    if (!queued) {
        return false;
    }

    if (for_seek) {
        ++seek_decodes;
    } else {
        pending.push_back(event);
    }

    return true;
}

void playback_audio::impl::prune(std::uint64_t time_ms) {
    voice_ends.erase(
        std::remove_if(voice_ends.begin(), voice_ends.end(),
                       [time_ms](std::uint64_t end) { return end <= time_ms; }),

        voice_ends.end());
}

bool playback_audio::impl::start_history_clip(const engine::media::clip &clip,
                                              std::uint64_t now) {
    if (audio == nullptr || clip.samples.empty() || clip.sample_rate <= 0) {
        return false;
    }

    audio->append_dry_voice(clip, &history.owner);

    const std::uint64_t duration =
        static_cast<std::uint64_t>(clip.samples.size()) * 1000u /
        static_cast<std::uint64_t>(clip.sample_rate);

    history.loading = false;
    history.end_ms = now + std::max<std::uint64_t>(duration, 1);

    return true;
}

bool playback_audio::impl::request_history(std::uint32_t utterance,
                                           const std::string &path) {
    const std::uint64_t current_epoch = history_epoch;
    std::shared_ptr<replay_voice_sink> target_sink = sink;

    return workers->submit([target_sink, current_epoch, path, utterance] {
        run_voice_job(target_sink, 0, current_epoch, path, false, 0, true,
                      utterance);
    });
}

void playback_audio::impl::accept_history(replay_voice_result &result) {
    if (result.epoch != history_epoch || !history.playing || !history.loading ||
        result.utterance != history.utterance) {
        return;
    }

    history.loading = false;

    if (!result.ok || result.clip == nullptr ||
        !start_history_clip(*result.clip,
                            static_cast<std::uint64_t>(SDL_GetTicks()))) {
        finish_history();
    }
}

void playback_audio::impl::drain_history_results() {
    std::deque<std::shared_ptr<replay_voice_result>> results;

    {
        const std::lock_guard<std::mutex> lock(sink->mutex);
        results.swap(sink->results);
    }

    std::deque<std::shared_ptr<replay_voice_result>> timeline;

    for (const std::shared_ptr<replay_voice_result> &result : results) {
        if (result->history) {
            accept_history(*result);
        } else {
            timeline.push_back(result);
        }
    }

    if (timeline.empty()) {
        return;
    }

    const std::lock_guard<std::mutex> lock(sink->mutex);

    for (const std::shared_ptr<replay_voice_result> &result : timeline) {
        sink->results.push_back(result);
    }
}

void playback_audio::impl::advance_history(std::uint64_t now) {
    if (!history.playing || history.loading || history.end_ms == 0) {
        return;
    }

    if (now < history.end_ms) {
        return;
    }

    finish_history();
}

void playback_audio::impl::finish_history() {
    const bool active =
        history.playing || history.loading || history.utterance != 0;

    ++history_epoch;

    history.playing = false;
    history.loading = false;
    history.utterance = 0;
    history.end_ms = 0;

    if (audio != nullptr && active) {
        audio->stop_voices(&history.owner);
    }
}

playback_audio::playback_audio(engine::core::task_pool &workers,
                               engine::media::audio *audio,
                               std::string directory)
    : impl_(std::make_unique<impl>()) {
    impl_->workers = &workers;
    impl_->audio = audio;
    impl_->directory = std::move(directory);
    impl_->sink = std::make_shared<replay_voice_sink>();
    impl_->sink->cache = std::make_shared<replay_voice_cache>();
}

/** Stops only the voices this track started; those started by a replay or
    backdrop that took the audio over keep sounding. */
playback_audio::~playback_audio() {
    stop_history();

    if (impl_->audio != nullptr) {
        impl_->audio->stop_voices(impl_.get());
    }
}

void playback_audio::attach(std::shared_ptr<const replay_source> source) {
    stop_history();

    impl_->source = std::move(source);
    impl_->rebuild_schedule();
    impl_->history_events.clear();

    if (impl_->source == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < impl_->source->events.size(); ++index) {
        const event &value = impl_->source->events[index];

        if (value.kind == event_kind::Voice && value.voice.utterance != 0) {
            impl_->history_events.emplace(value.voice.utterance, index);
        }
    }
}

void playback_audio::update(const play::room &room, std::uint64_t time_ms) {
    impl_->collect(room, time_ms);

    if (impl_->source == nullptr) {
        return;
    }

    const std::uint64_t limit = time_ms + voice_preload_ms;

    while (impl_->preload_cursor < impl_->schedule.size() &&
           impl_->start_of(impl_->schedule[impl_->preload_cursor]) <= limit) {
        impl_->preload(room, impl_->schedule[impl_->preload_cursor]);
        ++impl_->preload_cursor;
    }

    while (impl_->start_cursor < impl_->schedule.size() &&
           impl_->start_of(impl_->schedule[impl_->start_cursor]) <= time_ms) {
        impl_->start_voice(room, impl_->schedule[impl_->start_cursor], time_ms);
        ++impl_->start_cursor;
    }

    impl_->prune(time_ms);
    impl_->advance_history(static_cast<std::uint64_t>(SDL_GetTicks()));
}

void playback_audio::resume(const play::room &room, std::uint64_t time_ms,
                            const std::vector<std::size_t> &voices) {
    if (impl_->source == nullptr) {
        return;
    }

    impl_->reset_cursors(time_ms);

    for (std::size_t index : voices) {
        if (index >= impl_->source->events.size()) {
            continue;
        }

        const event &value = impl_->source->events[index];

        if (value.kind != event_kind::Voice || value.voice.duration_ms == 0) {
            continue;
        }

        const std::uint64_t offset = voice_offset_ms(value.voice, time_ms);

        if (offset >= value.voice.duration_ms) {
            continue;
        }

        if (!play::audible(room, value.voice.scene, room.current_scene())) {
            continue;
        }

        impl_->voice_ends.push_back(value.voice.start_ms +
                                    value.voice.duration_ms);

        const std::string path = voice_path(impl_->directory, value.voice.file);

        if (const std::shared_ptr<const engine::media::clip> cached =
                impl_->sink->cache->find(path);
            cached != nullptr) {
            impl_->start_clip(room, index, *cached, offset);
            continue;
        }

        impl_->submit(index, path, true, offset);
    }
}

void playback_audio::stop() {
    impl_->finish_history();

    if (impl_->audio != nullptr) {
        impl_->audio->stop_voices(impl_.get());
    }

    ++impl_->epoch;
    impl_->ready.clear();
    impl_->due.clear();
    impl_->pending.clear();
    impl_->voice_ends.clear();
    impl_->seek_decodes = 0;
}

bool playback_audio::busy() const { return impl_->seek_decodes > 0; }

bool playback_audio::active(std::uint64_t time_ms) const {
    for (std::uint64_t end : impl_->voice_ends) {
        if (time_ms < end) {
            return true;
        }
    }

    return false;
}

bool playback_audio::history_available(std::uint32_t utterance) const {
    if (utterance == 0 || impl_->source == nullptr) {
        return false;
    }

    const auto found = impl_->history_events.find(utterance);

    if (found == impl_->history_events.end() ||
        found->second >= impl_->source->events.size()) {
        return false;
    }

    const std::vector<std::uint32_t> &playable =
        impl_->source->available_utterances;

    return std::binary_search(playable.begin(), playable.end(), utterance);
}

void playback_audio::play_history(std::uint32_t utterance) {
    stop_history();

    if (!history_available(utterance)) {
        return;
    }

    impl_->history.utterance = utterance;
    impl_->history.playing = true;
    impl_->history.loading = false;
    impl_->history.end_ms = 0;

    const auto found = impl_->history_events.find(utterance);
    const voice_event &voice = impl_->source->events[found->second].voice;
    const std::string path = voice_path(impl_->directory, voice.file);

    if (const std::shared_ptr<const engine::media::clip> cached =
            impl_->sink->cache->find(path);
        cached != nullptr) {
        if (!impl_->start_history_clip(
                *cached, static_cast<std::uint64_t>(SDL_GetTicks()))) {
            impl_->finish_history();
        }

        return;
    }

    impl_->history.loading = true;

    if (!impl_->request_history(utterance, path)) {
        impl_->finish_history();
    }
}

void playback_audio::stop_history() { impl_->finish_history(); }

bool playback_audio::history_playing() const { return impl_->history.playing; }

void playback_audio::pump_history(std::uint64_t now_ms) {
    impl_->drain_history_results();
    impl_->advance_history(now_ms);
}

} // namespace mano::game::recording
