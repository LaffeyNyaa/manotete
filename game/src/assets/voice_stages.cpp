#include "manotete/game/assets/voice_stages.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice_pipeline.h"

namespace manotete::game::assets::voice_detail {
void voice_stages::mark_settled(voice_runtime &runtime,
                                const std::string &path) {
    std::scoped_lock lock(runtime.mutex);

    if (std::ranges::find(runtime.settled, path) == runtime.settled.end()) {
        runtime.settled.push_back(path);
    }
}

void voice_stages::push_chunk(voice_runtime &runtime,
                              const voice_request &request,
                              engine::media::voice_loudness_lock &loudness,
                              std::uint32_t sample_rate,
                              std::vector<std::int16_t> samples, bool last) {
    voice_chunk chunk;
    chunk.speaker = request.speaker;
    chunk.scene = request.scene;
    chunk.utterance = request.utterance;
    chunk.sample_rate = sample_rate;
    chunk.frame_count = static_cast<std::uint32_t>(samples.size());
    chunk.last = last;
    chunk.samples = std::move(samples);

    // Online services stream exactly the speech they produced, so holding a
    // quiet chunk back would cut real final consonants and devoiced endings
    // along with the closing chunk; normalization scales the gain only, and
    // the chunks measured before the utterance's gain locks ramp into it
    // instead of stepping, so measurement never delays the stream either.
    engine::media::voice_normalizer::apply_chunk(
        loudness, chunk.samples,
        {.sample_rate = chunk.sample_rate, .closing = last});

    const std::scoped_lock lock(runtime.mutex);

    if (runtime.stopping) {
        return;
    }

    runtime.results.push_back(std::move(chunk));
    runtime.condition.notify_all();
}

bool voice_stages::translate_stage(voice_runtime &runtime,
                                   engine::inference::bridge *model,
                                   const voice_request &request,
                                   std::string &speech) {
    std::string out_text;
    bool ok = false;

    if (runtime.mt_online) {
        voice_pipeline::emit_status(runtime, request,
                                    voice_status::Translating);

        ok = online_voice_io::translate_online(
            *runtime.online_client, runtime.online_config, request.text,
            request.target_language, request.terms.data(), request.terms.size(),
            [&runtime] { return runtime.is_cancelled(); }, out_text);
    } else if (model != nullptr) {
        const bool ready = model->translation_ready();

        if (ready) {
            voice_pipeline::emit_status(runtime, request,
                                        voice_status::Translating);
        }

        ok = ready &&
             model->translate(
                 request.text, request.target_language, request.terms.data(),
                 request.terms.size(),
                 [&runtime] { return runtime.is_cancelled(); }, out_text) &&
             !out_text.empty();
    }

    if (!ok) {
        if (!runtime.is_cancelled()) {
            engine::core::log_warning(engine::i18n::key::logTranslationDropped);
        }

        return false;
    }

    speech = std::move(out_text);
    return true;
}

std::uint32_t voice_stages::synthesize_stage(
    voice_runtime &runtime, const voice_request &request,
    engine::media::voice_loudness_lock &loudness, const std::string &speech,
    const std::string &voice_id) {
    voice_pipeline::emit_status(runtime, request, voice_status::Synthesizing);

    std::uint32_t sample_rate = 0;
    bool emitted = false;

    const bool synthesized = online_voice_io::synthesize_online(
        *runtime.online_client, runtime.online_config, speech, voice_id,
        request.target_language.empty() ? std::string{} : request.language,
        request.tone, [&runtime] { return runtime.is_cancelled(); },
        [&runtime, &request, &loudness, &sample_rate,
         &emitted](std::vector<std::int16_t> pcm, std::uint32_t rate) {
            sample_rate = rate;
            emitted = true;
            push_chunk(runtime, request, loudness, rate, std::move(pcm), false);
        });

    if (!synthesized && !emitted && !runtime.is_cancelled()) {
        engine::core::log_warning(engine::i18n::key::logSynthesisDropped);
    }

    return sample_rate;
}
} // namespace manotete::game::assets::voice_detail
