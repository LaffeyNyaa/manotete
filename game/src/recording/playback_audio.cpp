#include "playback_audio.h"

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

#include "mano/engine/core/log.h"
#include "mano/engine/core/task.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"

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

/** The voice track that started the clips audible right now. Two recordings
    overlap while the menu backdrop hands the stage over to a replay or to the
    next recording, and the one torn down later must not silence the voices the
    newcomer already started. */
const void *&voice_owner() {
    static const void *owner = nullptr;
    return owner;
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

    std::size_t event = 0;
    std::uint64_t epoch = 0;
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
                   std::uint64_t offset_ms) {
    auto result = std::make_shared<replay_voice_result>();
    result->event = event;
    result->epoch = epoch;
    result->for_seek = for_seek;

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

    /** Index of the first journal event whose voice part was handled. */
    std::size_t next_voice = 0;

    std::uint64_t epoch = 0;
    std::size_t seek_decodes = 0;

    std::map<std::size_t, std::shared_ptr<const engine::media::clip>> ready;
    std::map<std::size_t, bool> due;
    std::vector<std::size_t> pending;
    std::vector<std::uint64_t> voice_ends;

    void collect(const play::room &room, std::uint64_t time_ms);

    void accept(replay_voice_result &result, const play::room &room,
                std::uint64_t time_ms);

    void preload(const play::room &room, std::uint64_t time_ms,
                 std::size_t next_event);

    void start_due(const play::room &room, std::size_t event);

    void start_clip(const play::room &room, const voice_event &voice,
                    const engine::media::clip &clip, std::uint64_t offset_ms);

    void submit(std::size_t event, const std::string &path, bool for_seek,
                std::uint64_t offset_ms);

    void prune(std::uint64_t time_ms);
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
            start_clip(room, value.voice, *result.clip, 0);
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

    const std::uint64_t offset =
        time_ms > value.voice.start_ms ? time_ms - value.voice.start_ms : 0;

    start_clip(room, value.voice, *result.clip, offset);
}

void playback_audio::impl::preload(const play::room &room,
                                   std::uint64_t time_ms,
                                   std::size_t next_event) {
    const std::uint64_t limit = time_ms + voice_preload_ms;

    for (std::size_t index = next_event; index < source->events.size();
         ++index) {
        const event &value = source->events[index];

        if (value.time_ms > limit) {
            break;
        }

        if (value.kind != event_kind::Voice || value.voice.duration_ms == 0) {
            continue;
        }

        if (ready.contains(index) || due.contains(index) ||
            std::find(pending.begin(), pending.end(), index) != pending.end()) {
            continue;
        }

        if (!play::audible(room, value.voice.scene, room.current_scene())) {
            continue;
        }

        const std::string path = voice_path(directory, value.voice.file);

        if (sink->cache->find(path) != nullptr) {
            continue;
        }

        submit(index, path, false, 0);
    }
}

void playback_audio::impl::start_due(const play::room &room,
                                     std::size_t event_index) {
    const event &value = source->events[event_index];
    const voice_event &voice = value.voice;

    if (voice.duration_ms == 0 ||
        !play::audible(room, voice.scene, room.current_scene())) {
        return;
    }

    voice_ends.push_back(voice.start_ms + voice.duration_ms);

    const auto stored = ready.find(event_index);

    if (stored != ready.end()) {
        std::shared_ptr<const engine::media::clip> clip =
            std::move(stored->second);

        ready.erase(stored);
        start_clip(room, voice, *clip, 0);
        return;
    }

    const std::string path = voice_path(directory, voice.file);

    if (const std::shared_ptr<const engine::media::clip> cached =
            sink->cache->find(path);
        cached != nullptr) {
        start_clip(room, voice, *cached, 0);
        return;
    }

    due[event_index] = true;

    if (std::find(pending.begin(), pending.end(), event_index) ==
        pending.end()) {
        submit(event_index, path, false, 0);
    }
}

void playback_audio::impl::start_clip(const play::room &room,
                                      const voice_event &voice,
                                      const engine::media::clip &clip,
                                      std::uint64_t offset_ms) {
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
                        voice.scene, indoor_echo);

    voice_owner() = this;
}

void playback_audio::impl::submit(std::size_t event, const std::string &path,
                                  bool for_seek, std::uint64_t offset_ms) {
    const std::uint64_t current_epoch = epoch;
    std::shared_ptr<replay_voice_sink> target_sink = sink;

    const bool queued = workers->submit(
        [target_sink, event, current_epoch, path, for_seek, offset_ms] {
            run_voice_job(target_sink, event, current_epoch, path, for_seek,
                          offset_ms);
        });

    if (!queued) {
        return;
    }

    if (for_seek) {
        ++seek_decodes;
    } else {
        pending.push_back(event);
    }
}

void playback_audio::impl::prune(std::uint64_t time_ms) {
    voice_ends.erase(
        std::remove_if(voice_ends.begin(), voice_ends.end(),
                       [time_ms](std::uint64_t end) { return end <= time_ms; }),

        voice_ends.end());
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

/** Releases the voices this track started, and leaves those of a track that
    took the audio over since then alone. */
playback_audio::~playback_audio() {
    if (impl_->audio != nullptr && voice_owner() == impl_.get()) {
        impl_->audio->stop_voices();

        voice_owner() = nullptr;
    }
}

void playback_audio::attach(std::shared_ptr<const replay_source> source) {
    impl_->source = std::move(source);
    impl_->next_voice = 0;
}

void playback_audio::update(const play::room &room, std::uint64_t time_ms,
                            std::size_t next_event) {
    impl_->collect(room, time_ms);

    if (impl_->source == nullptr) {
        return;
    }

    const std::size_t applied =
        std::min(next_event, impl_->source->events.size());

    impl_->preload(room, time_ms, applied);

    while (impl_->next_voice < applied) {
        const std::size_t index = impl_->next_voice;

        if (impl_->source->events[index].kind == event_kind::Voice) {
            impl_->start_due(room, index);
        }

        impl_->next_voice = index + 1;
    }

    impl_->prune(time_ms);
}

void playback_audio::resume(const play::room &room, std::uint64_t time_ms,
                            const std::vector<std::size_t> &voices,
                            std::size_t next_event) {
    if (impl_->source == nullptr) {
        return;
    }

    impl_->next_voice = std::min(next_event, impl_->source->events.size());

    for (std::size_t index : voices) {
        if (index >= impl_->source->events.size()) {
            continue;
        }

        const event &value = impl_->source->events[index];

        if (value.kind != event_kind::Voice || value.voice.duration_ms == 0) {
            continue;
        }

        if (!play::audible(room, value.voice.scene, room.current_scene())) {
            continue;
        }

        impl_->voice_ends.push_back(value.voice.start_ms +
                                    value.voice.duration_ms);

        const std::string path = voice_path(impl_->directory, value.voice.file);

        const std::uint64_t offset =
            time_ms > value.voice.start_ms ? time_ms - value.voice.start_ms : 0;

        if (const std::shared_ptr<const engine::media::clip> cached =
                impl_->sink->cache->find(path);
            cached != nullptr) {
            impl_->start_clip(room, value.voice, *cached, offset);
            continue;
        }

        impl_->submit(index, path, true, offset);
    }
}

void playback_audio::stop(std::size_t next_event) {
    if (impl_->audio != nullptr && voice_owner() == impl_.get()) {
        impl_->audio->stop_voices();

        voice_owner() = nullptr;
    }

    ++impl_->epoch;
    impl_->ready.clear();
    impl_->due.clear();
    impl_->pending.clear();
    impl_->voice_ends.clear();
    impl_->seek_decodes = 0;

    impl_->next_voice = impl_->source != nullptr
                            ? std::min(next_event, impl_->source->events.size())
                            : next_event;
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

} // namespace mano::game::recording
