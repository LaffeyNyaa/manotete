#include "mano/game/assets/voice.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/inference/bridge.h"
#include "mano/engine/online/dashscope.h"
#include "mano/engine/online/fishaudio.h"

#include "mano/game/assets/online_voice.h"
#include "mano/game/assets/voice_pipeline.h"
#include "mano/game/assets/voiceprint_cache.h"

namespace mano::game::assets {

namespace {

bool holds(voice_detail::voice_runtime &runtime, const std::string &path) {
    const std::lock_guard<std::mutex> lock(runtime.mutex);

    return std::find(runtime.settled.begin(), runtime.settled.end(), path) !=
           runtime.settled.end();
}

void run_loader(voice_detail::voice_runtime &runtime) {
    std::unique_ptr<engine::inference::bridge> loaded;
    bool model_ready = false;

    if (!runtime.tts_online) {
        engine::core::log_info(engine::i18n::key::logVoiceModelLoading);

        try {
            loaded = std::make_unique<engine::inference::bridge>();

            model_ready = loaded->load_model(
                [&runtime]() { return runtime.is_cancelled(); });
        } catch (const std::exception &error) {
            engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                    error.what());
        } catch (...) {
            engine::core::log_error(
                engine::i18n::key::logUnexpectedErrorUnknown);
        }

        if (!model_ready) {
            loaded.reset();
        }
    }

    if (runtime.load_translation && !runtime.mt_online) {
        bool proceed = false;

        {
            std::lock_guard<std::mutex> lock(runtime.mutex);
            runtime.phase = voice_phase::Translation;
            proceed = !runtime.stopping;
        }

        if (proceed) {
            if (model_ready) {
                try {
                    if (loaded->load_translation(
                            [&runtime]() { return runtime.is_cancelled(); })) {
                        engine::core::log_info(
                            engine::i18n::key::logTranslationModelLoaded);

                    } else if (!runtime.is_cancelled()) {
                        engine::core::log_warning(
                            engine::i18n::key::logTranslationModelUnavailable);
                    }
                } catch (const std::exception &error) {
                    engine::core::log_error(
                        engine::i18n::key::logUnexpectedError, error.what());
                } catch (...) {
                    engine::core::log_error(
                        engine::i18n::key::logUnexpectedErrorUnknown);
                }
            } else if (runtime.tts_online) {
                try {
                    loaded = engine::inference::bridge::translation_only(
                        [&runtime]() { return runtime.is_cancelled(); });

                    engine::core::log_info(
                        engine::i18n::key::logTranslationModelLoaded);
                } catch (const std::exception &) {
                    if (!runtime.is_cancelled()) {
                        engine::core::log_warning(
                            engine::i18n::key::logTranslationModelUnavailable);
                    }
                } catch (...) {
                    engine::core::log_error(
                        engine::i18n::key::logUnexpectedErrorUnknown);
                }
            }
        }
    }

    bool cancelled_load = false;
    bool ready = false;

    {
        std::lock_guard<std::mutex> lock(runtime.mutex);

        runtime.local_loading = false;

        if (runtime.stopping) {
            cancelled_load = true;
        } else {
            runtime.inference = std::move(loaded);
            ready = runtime.tts_online || model_ready;
            runtime.state = ready ? voice_state::Ready : voice_state::Failed;
        }
    }

    if (!runtime.tts_online && cancelled_load) {
        engine::core::log_info(engine::i18n::key::logInferenceCancelled);
    } else if (!runtime.tts_online && ready) {
        engine::core::log_info(engine::i18n::key::logVoiceModelReady);
    } else if (!runtime.tts_online) {
        engine::core::log_error(engine::i18n::key::logVoiceModelFailed);
    }

    runtime.condition.notify_all();
}

void run_worker(voice_detail::voice_runtime &runtime) {
    const bool needs_local = runtime.local_needed();

    for (;;) {
        voice_detail::voice_request request;
        std::string speaker_path;
        engine::inference::bridge *model = nullptr;
        bool prepare = false;

        {
            std::unique_lock<std::mutex> lock(runtime.mutex);

            runtime.condition.wait(lock, [&runtime, needs_local]() {
                return runtime.stopping ||
                       (runtime.state == voice_state::Ready &&
                        !(runtime.requests.empty() &&
                          runtime.prepares.empty()) &&
                        !(needs_local && runtime.local_loading));
            });

            if (runtime.stopping) {
                return;
            }

            if (needs_local) {
                model = runtime.inference.get();
            }

            if (!runtime.requests.empty()) {
                request = std::move(runtime.requests.front());
                runtime.requests.pop_front();
            } else {
                prepare = true;
                runtime.preparing = true;
                speaker_path = std::move(runtime.prepares.front());
                runtime.prepares.pop_front();
            }
        }

        try {
            if (prepare) {
                if (runtime.tts_online) {
                    voice_detail::ensure_cloned(runtime, speaker_path);
                } else if (!voice_detail::make_voiceprint(runtime, *model,
                                                          speaker_path) &&
                           !runtime.is_cancelled()) {
                    voice_detail::record_failure(runtime, speaker_path,
                                                 std::string());
                }
            } else {
                voice_detail::run_request(runtime, model, request);
            }
        } catch (const std::exception &error) {
            if (prepare && !runtime.is_cancelled()) {
                voice_detail::record_failure(runtime, speaker_path,
                                             error.what());
            } else {
                engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                        error.what());
            }
        } catch (...) {
            if (prepare && !runtime.is_cancelled()) {
                voice_detail::record_failure(
                    runtime, speaker_path,
                    std::string(engine::i18n::tr(
                        engine::i18n::key::logUnexpectedErrorUnknown)));
            } else {
                engine::core::log_error(
                    engine::i18n::key::logUnexpectedErrorUnknown);
            }
        }

        if (prepare) {
            const std::lock_guard<std::mutex> lock(runtime.mutex);
            runtime.preparing = false;
        } else {
            voice_detail::emit_status(runtime, request, voice_status::Clear);
        }
    }
}

} // namespace

struct voice::impl {
    voice_detail::voice_runtime runtime;
};

voice::voice(const std::string &user_dir) : impl_(std::make_unique<impl>()) {
    impl_->runtime.voiceprints = std::make_unique<voiceprint_cache>(user_dir);
}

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

    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.running || runtime.stopping) {
        return;
    }

    const bool local_speech = !backend.tts_online;
    const bool local_translation = translation && !backend.mt_online;

    runtime.tts_online = backend.tts_online;
    runtime.mt_online = backend.mt_online;
    runtime.online_config = backend.online;
    runtime.load_translation = translation;

    if (backend.tts_online) {
        engine::core::log_info(engine::i18n::key::logOnlineVoiceEnabled);
    }

    if (backend.tts_online || backend.mt_online) {
        runtime.online_client =
            std::make_unique<engine::online::dashscope_client>();
    }

    runtime.phase = !local_speech && local_translation
                        ? voice_phase::Translation
                        : voice_phase::Speech;

    runtime.state = (local_speech || local_translation) ? voice_state::Loading
                                                        : voice_state::Ready;

    runtime.running = true;
    runtime.cancelled.store(false);

    try {
        if (local_speech || local_translation) {
            runtime.local_loading = true;

            runtime.loader = std::thread(
                [impl = impl_.get()]() { run_loader(impl->runtime); });
        }

        runtime.worker =
            std::thread([impl = impl_.get()]() { run_worker(impl->runtime); });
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
        std::lock_guard<std::mutex> lock(runtime.mutex);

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
    std::lock_guard<std::mutex> lock(impl_->runtime.mutex);
    return impl_->runtime.state;
}

voice_phase voice::phase() const {
    std::lock_guard<std::mutex> lock(impl_->runtime.mutex);
    return impl_->runtime.phase;
}

void voice::enqueue(std::uint32_t speaker, std::int32_t scene,
                    const std::string &text, const std::string &speaker_path,
                    const std::string &language,
                    const std::string &target_language, const data::term *terms,
                    std::size_t term_count, const std::string &reference_id) {
    if (text.empty()) {
        return;
    }

    const bool translate = !target_language.empty();

    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (!voice_source_available(runtime.tts_online,
                                runtime.online_config.tts_provider,
                                speaker_path, reference_id)) {
        return;
    }

    if (runtime.stopping || runtime.state != voice_state::Ready ||
        runtime.requests.size() >= voice_detail::request_capacity) {
        return;
    }

    voice_detail::voice_request request;
    request.speaker = speaker;
    request.scene = scene;
    request.utterance = runtime.next_utterance++;
    request.text = text;
    request.speaker_path = speaker_path;

    if (runtime.tts_online && runtime.online_config.tts_provider ==
                                  engine::online::fishaudio_provider_id) {
        request.reference_id = reference_id;
    }

    request.language = language;

    if (translate) {
        request.target_language = target_language;

        if (terms != nullptr && term_count > 0) {
            request.terms.reserve(term_count);

            for (std::size_t i = 0; i < term_count; ++i) {
                request.terms.push_back(
                    engine::inference::term{terms[i].source, terms[i].target});
            }
        }
    }

    runtime.requests.push_back(std::move(request));
    runtime.condition.notify_all();
}

void voice::prepare(const std::string &speaker_path,
                    const std::string &reference_id) {
    if (speaker_path.empty()) {
        return;
    }

    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.tts_online &&
        runtime.online_config.tts_provider ==
            engine::online::fishaudio_provider_id &&
        !reference_id.empty()) {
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

    std::lock_guard<std::mutex> lock(runtime.mutex);

    return runtime.prepares.size() + (runtime.preparing ? 1U : 0U);
}

bool voice::prepared(const std::string &speaker_path,
                     const std::string &reference_id) const {
    {
        const std::lock_guard<std::mutex> lock(impl_->runtime.mutex);

        if (impl_->runtime.tts_online &&
            impl_->runtime.online_config.tts_provider ==
                engine::online::fishaudio_provider_id &&
            !reference_id.empty()) {
            return true;
        }
    }

    return holds(impl_->runtime, speaker_path);
}

std::string voice::failure() const {
    const std::lock_guard<std::mutex> lock(impl_->runtime.mutex);

    return impl_->runtime.failure_reason;
}

std::size_t voice::failure_count() const {
    const std::lock_guard<std::mutex> lock(impl_->runtime.mutex);

    return impl_->runtime.failures.size();
}

bool voice::poll(voice_chunk &out) {
    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.results.empty()) {
        return false;
    }

    out = std::move(runtime.results.front());
    runtime.results.pop_front();
    return true;
}

bool voice::poll_status(voice_status_event &out) {
    voice_detail::voice_runtime &runtime = impl_->runtime;

    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.statuses.empty()) {
        return false;
    }

    out = runtime.statuses.front();
    runtime.statuses.pop_front();
    return true;
}

} // namespace mano::game::assets
