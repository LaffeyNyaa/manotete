#include "manotete/game/assets/voice.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice_pipeline.h"
#include "manotete/game/assets/voice_worker_loop.h"

namespace manotete::game::assets {
struct voice::impl {
    voice_detail::voice_runtime runtime;
};

voice::voice() : impl_(std::make_unique<impl>()) {}

voice::~voice() {
    stop();

    if (impl_->runtime.loader.joinable()) {
        impl_->runtime.loader.join();
    }

    if (impl_->runtime.worker.joinable()) {
        impl_->runtime.worker.join();
    }

    impl_->runtime.inference.reset();
    impl_->runtime.online_client.reset();
}

void voice::start(bool translation, const voice_backend &backend) {
    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::scoped_lock lock(runtime.mutex);

    if (runtime.running || runtime.stopping) {
        return;
    }

    const bool local_translation = translation && !backend.mt_online;

    runtime.mt_online = backend.mt_online;
    runtime.online_config = backend.online;
    runtime.load_translation = translation;

    engine::core::log_info(engine::i18n::key::logOnlineVoiceEnabled);

    runtime.online_client =
        std::make_unique<engine::online::dashscope_client>();

    runtime.phase =
        local_translation ? voice_phase::Translation : voice_phase::Speech;

    runtime.state =
        local_translation ? voice_state::Loading : voice_state::Ready;

    runtime.running = true;
    runtime.cancelled.store(false);

    try {
        if (local_translation) {
            runtime.local_loading = true;

            runtime.loader = std::thread([impl = impl_.get()] {
                detail::voice_worker_loop::run_loader(impl->runtime);
            });
        }

        runtime.worker = std::thread([impl = impl_.get()] {
            detail::voice_worker_loop::run_worker(impl->runtime);
        });
    } catch (const std::exception &) {
        engine::core::log_warning(engine::i18n::key::logVoiceThreadFailed);
        runtime.cancelled.store(true);
        runtime.local_loading = false;
        runtime.state = voice_state::Failed;
        runtime.condition.notify_all();
    }
}

void voice::stop() {
    voice_detail::voice_runtime &runtime = impl_->runtime;

    runtime.cancelled.store(true);

    {
        std::scoped_lock lock(runtime.mutex);

        if (runtime.stopping) {
            return;
        }

        runtime.stopping = true;
        runtime.prepares.clear();
        runtime.settled.clear();
        runtime.preparing = false;

        if (runtime.state == voice_state::Loading) {
            runtime.state = voice_state::Failed;
        }
    }

    runtime.condition.notify_all();
}

voice_state voice::state() const {
    std::scoped_lock lock(impl_->runtime.mutex);
    return impl_->runtime.state;
}

voice_phase voice::phase() const {
    std::scoped_lock lock(impl_->runtime.mutex);
    return impl_->runtime.phase;
}

std::uint32_t voice::enqueue(const voice_submission &submission) {
    if (submission.text.empty()) {
        return 0;
    }

    const bool translate = !submission.target_language.empty();

    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::scoped_lock lock(runtime.mutex);

    if (!voice_source_available({
            .provider = runtime.online_config.tts_provider,
            .sample = submission.speaker_path,
            .reference_id = submission.reference_id,
        })) {
        return 0;
    }

    if (runtime.stopping || runtime.state != voice_state::Ready ||
        runtime.requests.size() >= voice_detail::request_capacity) {
        return 0;
    }

    voice_detail::voice_request request;
    request.speaker = submission.speaker;
    request.scene = submission.scene;

    request.utterance = submission.utterance != 0 ? submission.utterance
                                                  : runtime.next_utterance++;

    request.text = submission.text;
    request.speaker_path = submission.speaker_path;
    request.tone = submission.tone;

    if (runtime.online_config.tts_provider ==
        engine::online::fishaudio_provider_id) {
        request.reference_id = submission.reference_id;
    }

    request.language = submission.language;

    if (translate) {
        request.target_language = submission.target_language;

        if (!submission.terms.empty()) {
            request.terms.reserve(submission.terms.size());

            for (const data::term &entry : submission.terms) {
                request.terms.push_back(engine::inference::term{
                    .source = entry.source,
                    .target = entry.target,
                });
            }
        }
    }

    runtime.requests.push_back(std::move(request));
    runtime.condition.notify_all();
    return runtime.requests.back().utterance;
}

void voice::prepare(const std::string &speaker_path) {
    if (speaker_path.empty()) {
        return;
    }

    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::scoped_lock lock(runtime.mutex);

    if (runtime.online_config.tts_provider ==
        engine::online::fishaudio_provider_id) {
        return;
    }

    if (runtime.stopping || runtime.state != voice_state::Ready) {
        return;
    }

    runtime.prepares.push_back(speaker_path);
    runtime.condition.notify_all();
}

std::size_t voice::prepare_pending() const {
    voice_detail::voice_runtime &runtime = impl_->runtime;
    std::scoped_lock lock(runtime.mutex);
    return runtime.prepares.size() + (runtime.preparing ? 1U : 0U);
}

bool voice::prepared(const std::string &speaker_path) const {
    {
        const std::scoped_lock lock(impl_->runtime.mutex);

        if (impl_->runtime.online_config.tts_provider ==
            engine::online::fishaudio_provider_id) {
            return true;
        }
    }

    return detail::voice_worker_loop::holds(impl_->runtime, speaker_path);
}

std::string voice::failure() const {
    const std::scoped_lock lock(impl_->runtime.mutex);
    return impl_->runtime.failure_reason;
}

std::size_t voice::failure_count() const {
    const std::scoped_lock lock(impl_->runtime.mutex);
    return impl_->runtime.failures.size();
}

bool voice::poll(voice_chunk &out) {
    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::scoped_lock lock(runtime.mutex);

    if (runtime.results.empty()) {
        return false;
    }

    out = std::move(runtime.results.front());
    runtime.results.pop_front();
    return true;
}

bool voice::poll_status(voice_status_event &out) {
    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::scoped_lock lock(runtime.mutex);

    if (runtime.statuses.empty()) {
        return false;
    }

    out = runtime.statuses.front();
    runtime.statuses.pop_front();
    return true;
}
} // namespace manotete::game::assets
