#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "mano/engine/inference/bridge.h"
#include "mano/engine/online/dashscope.h"

#include "mano/game/assets/voice.h"
#include "mano/game/assets/voice_tail.h"
#include "mano/game/assets/voiceprint_cache.h"

namespace mano::game::assets::voice_detail {

inline constexpr std::size_t request_capacity = 8;
inline constexpr std::size_t status_capacity = request_capacity * 3;

/** One utterance waiting for the worker, with the glossary its translation
    receives. */
struct voice_request {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    std::uint32_t utterance = 0;
    std::string text;
    std::string speaker_path;
    std::string language;
    std::string target_language;
    std::vector<engine::inference::term> terms;
};

/** Loudness normalizer state, carried across chunks so the gain stays smooth
    within and across utterances. */
struct voice_normalizer {
    float gain = 1.0f;
    float hold = 0.0f;
};

/** Everything the loader thread, the worker thread and the public API share;
    the voice class owns exactly one. */
struct voice_runtime {
    std::mutex mutex;
    std::condition_variable condition;
    std::thread loader;
    std::thread worker;
    std::unique_ptr<engine::inference::bridge> inference;
    std::unique_ptr<engine::online::dashscope_client> online_client;
    std::unique_ptr<voiceprint_cache> voiceprints;
    voice_state state = voice_state::Failed;
    voice_phase phase = voice_phase::Speech;
    std::atomic<bool> cancelled{false};
    bool load_translation = false;
    bool tts_online = false;
    bool mt_online = false;
    bool local_loading = false;
    voice_online_config online_config;
    std::map<std::string, std::string> voice_ids;
    bool stopping = false;
    bool running = false;
    std::deque<voice_request> requests;
    std::deque<std::string> prepares;
    std::deque<voice_chunk> results;
    std::deque<voice_status_event> statuses;
    std::vector<std::string> settled;

    /** What the loading screen reports while samples fail to prepare: the
        reason of the last failure, kept because an exhausted quota otherwise
        looks like a slow machine. */
    std::string failure_reason;

    /** The samples that already failed, so a character whose voice never
        becomes usable is reported once instead of on every utterance. */
    std::vector<std::string> failures;

    std::uint32_t next_utterance = 1;
    bool preparing = false;
    voice_normalizer voice_loudness;
    voice_tail voice_tail_state;

    bool is_cancelled() const { return cancelled.load(); }

    bool local_needed() const {
        return !tts_online || (load_translation && !mt_online);
    }
};

/** Reports one stage change of `request` to the public API. */
void emit_status(voice_runtime &runtime, const voice_request &request,
                 voice_status status);

/** Counts one sample that never became usable and logs why, so a failure the
    pipeline merely works around still reaches the console and the loading
    screen. */
void record_failure(voice_runtime &runtime, const std::string &path,
                    const std::string &reason);

/** Makes the voice print of `path` ready, reusing the disk cache when this
    sample and model were encoded before. */
bool make_voiceprint(voice_runtime &runtime, engine::inference::bridge &model,
                     const std::string &path);

/** The cloned online voice id of `path`, enrolling the sample on first use. */
std::string ensure_cloned(voice_runtime &runtime, const std::string &path);

/** Runs one request through the translation and synthesis stages, delivering
    its chunks to the public API. */
void run_request(voice_runtime &runtime, engine::inference::bridge *model,
                 const voice_request &request);

} // namespace mano::game::assets::voice_detail
