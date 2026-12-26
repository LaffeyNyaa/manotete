#include "manotete/game/assets/voice_worker_loop.h"

#include <exception>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <thread>
#include <utility>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice_internal_types.h"
#include "manotete/game/assets/voice_pipeline.h"

namespace manotete::game::assets::detail {
bool voice_worker_loop::holds(voice_detail::voice_runtime &runtime,
                              const std::string &path) {
    const std::scoped_lock lock(runtime.mutex);
    return std::ranges::find(runtime.settled, path) != runtime.settled.end();
}

void voice_worker_loop::run_loader(voice_detail::voice_runtime &runtime) {
    std::unique_ptr<engine::inference::bridge> loaded;

    {
        std::scoped_lock lock(runtime.mutex);
        runtime.phase = voice_phase::Translation;
    }

    try {
        loaded = engine::inference::bridge::translation_only(
            [&runtime] { return runtime.is_cancelled(); });
    } catch (const std::exception &) {
        loaded.reset();

        if (!runtime.is_cancelled()) {
            engine::core::log_warning(
                engine::i18n::key::logTranslationModelUnavailable);
        }
    } catch (...) {
        loaded.reset();
        engine::core::log_error(engine::i18n::key::logUnexpectedErrorUnknown);
    }

    {
        std::scoped_lock lock(runtime.mutex);

        runtime.local_loading = false;

        if (!runtime.stopping) {
            runtime.inference = std::move(loaded);

            runtime.state = runtime.inference != nullptr &&
                                    runtime.inference->translation_ready()
                                ? voice_state::Ready
                                : voice_state::Failed;

            if (runtime.state == voice_state::Ready) {
                engine::core::log_info(
                    engine::i18n::key::logTranslationModelLoaded);
            }
        }
    }

    runtime.condition.notify_all();
}

worker_unit voice_worker_loop::take_unit(voice_detail::voice_runtime &runtime,
                                         bool needs_local) {
    std::unique_lock<std::mutex> lock(runtime.mutex);

    runtime.condition.wait(lock, [&runtime, needs_local] {
        return runtime.stopping ||
               (runtime.state == voice_state::Ready &&
                !(runtime.requests.empty() && runtime.prepares.empty()) &&
                !(needs_local && runtime.local_loading));
    });

    worker_unit unit;

    if (runtime.stopping) {
        unit.stop = true;
        return unit;
    }

    if (needs_local) {
        unit.model = runtime.inference.get();
    }

    if (!runtime.requests.empty()) {
        unit.request = std::move(runtime.requests.front());
        runtime.requests.pop_front();
        return unit;
    }

    unit.prepare = true;
    runtime.preparing = true;
    unit.speaker_path = std::move(runtime.prepares.front());
    runtime.prepares.pop_front();
    return unit;
}

void voice_worker_loop::run_worker(voice_detail::voice_runtime &runtime) {
    const bool needs_local = runtime.local_needed();

    for (;;) {
        worker_unit unit = take_unit(runtime, needs_local);

        if (unit.stop) {
            return;
        }

        try {
            if (unit.prepare) {
                voice_detail::voice_pipeline::ensure_cloned(runtime,
                                                            unit.speaker_path);
            } else {
                voice_detail::voice_pipeline::run_request(runtime, unit.model,
                                                          unit.request);
            }
        } catch (const std::exception &error) {
            if (unit.prepare && !runtime.is_cancelled()) {
                voice_detail::voice_pipeline::record_failure(
                    runtime, unit.speaker_path, error.what());
            } else {
                engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                        error.what());
            }
        } catch (...) {
            if (unit.prepare && !runtime.is_cancelled()) {
                voice_detail::voice_pipeline::record_failure(
                    runtime, unit.speaker_path,
                    std::string(engine::i18n::tr(
                        engine::i18n::key::logUnexpectedErrorUnknown)));
            } else {
                engine::core::log_error(
                    engine::i18n::key::logUnexpectedErrorUnknown);
            }
        }

        if (unit.prepare) {
            const std::scoped_lock lock(runtime.mutex);
            runtime.preparing = false;
        } else {
            voice_detail::voice_pipeline::emit_status(runtime, unit.request,
                                                      voice_status::Clear);
        }
    }
}
} // namespace manotete::game::assets::detail
