#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/inference/api.h"
#include "manotete/inference/cancel.h"
#include "manotete/inference/log.h"
#include "manotete/inference/session.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/translator.h"

namespace {
void report_translation_attach(std::uint32_t resident) {
    if (resident == 0) {
        manotete::inference::log_record(
            manotete_log_level::Warning,
            manotete_log_stage::TranslationGpuAttachFailed);

        return;
    }

    manotete::inference::log_record(manotete_log_level::Info,
                                    manotete_log_stage::TranslationGpuAttached,
                                    static_cast<std::int64_t>(resident));
}
} // namespace

manotete_inference *manotete_inference_create_translation(
    const char *model_path, std::int32_t gpu_layers,
    bool (*cancelled)(void *userdata), void *cancelled_userdata) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    try {
        if (model_path == nullptr) {
            manotete::inference::log_record(
                manotete_log_level::Error,
                manotete_log_stage::ModelPathMissing);

            return nullptr;
        }

        // The C string is null-checked above, so the view is safe to build.
        const std::string_view path{model_path};

        auto inference = std::make_unique<manotete_inference>();

        manotete::inference::log_record(manotete_log_level::Info,
                                        manotete_log_stage::TranslationLoading,
                                        path);

        auto model =
            std::make_unique<manotete::inference::translate::translator>(path);

        auto vocab =
            std::make_unique<manotete::inference::text::tokenizer>(path);

        manotete::inference::check_cancelled();

        manotete::inference::log_record(
            manotete_log_level::Info,
            manotete_log_stage::TranslationWeightsLoaded);

        inference->vram_budget =
            manotete::inference::prepare_device(*inference, gpu_layers);

        if (gpu_layers != 0 && inference->gpu != nullptr &&
            inference->vram_budget != 0) {
            const std::uint32_t resident = model->gpu_attach(
                *inference->gpu,
                manotete::inference::translation_plan(*inference, *model));

            manotete::inference::check_cancelled();

            report_translation_attach(resident);
        }

        inference->translation = std::move(model);
        inference->translation_tokenizer = std::move(vocab);

        manotete::inference::check_cancelled();

        manotete::inference::log_record(
            manotete_log_level::Info,
            manotete_log_stage::TranslationModelReady);

        return inference.release();
    } catch (const manotete::inference::cancelled_error &) {
        manotete::inference::log_record(
            manotete_log_level::Info,
            manotete_log_stage::TranslationLoadingCancelled);

        return nullptr;
    } catch (const std::exception &) {
        manotete::inference::log_record(
            manotete_log_level::Error,
            manotete_log_stage::TranslationLoadingFailed);

        return nullptr;
    } catch (...) {
        manotete::inference::log_record(
            manotete_log_level::Error,
            manotete_log_stage::TranslationLoadingFailed);

        return nullptr;
    }
}

bool manotete_inference_load_translation(manotete_inference *inference,
                                         const char *model_path,
                                         std::int32_t gpu_layers,
                                         bool (*cancelled)(void *userdata),
                                         void *cancelled_userdata) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    try {
        if (inference == nullptr || model_path == nullptr) {
            manotete::inference::log_record(
                manotete_log_level::Error,
                manotete_log_stage::ModelPathMissing);

            return false;
        }

        // The C string is null-checked above, so the view is safe to build.
        const std::string_view path{model_path};

        if (inference->translation != nullptr) {
            return true;
        }

        manotete::inference::log_record(manotete_log_level::Info,
                                        manotete_log_stage::TranslationLoading,
                                        path);

        auto model =
            std::make_unique<manotete::inference::translate::translator>(path);

        auto vocab =
            std::make_unique<manotete::inference::text::tokenizer>(path);

        manotete::inference::check_cancelled();

        manotete::inference::log_record(
            manotete_log_level::Info,
            manotete_log_stage::TranslationWeightsLoaded);

        if (gpu_layers != 0 && inference->gpu != nullptr &&
            inference->vram_budget != 0) {
            const std::uint32_t resident = model->gpu_attach(
                *inference->gpu,
                manotete::inference::translation_plan(*inference, *model));

            manotete::inference::check_cancelled();

            report_translation_attach(resident);
        }

        inference->translation = std::move(model);
        inference->translation_tokenizer = std::move(vocab);

        manotete::inference::log_record(
            manotete_log_level::Info,
            manotete_log_stage::TranslationModelReady);

        return true;
    } catch (const manotete::inference::cancelled_error &) {
        manotete::inference::log_record(
            manotete_log_level::Info,
            manotete_log_stage::TranslationLoadingCancelled);

        return false;
    } catch (const std::exception &) {
        manotete::inference::log_record(
            manotete_log_level::Error,
            manotete_log_stage::TranslationLoadingFailed);

        return false;
    } catch (...) {
        manotete::inference::log_record(
            manotete_log_level::Error,
            manotete_log_stage::TranslationLoadingFailed);

        return false;
    }
}

void manotete_inference_unload_translation(manotete_inference *inference) {
    if (inference == nullptr) {
        return;
    }

    try {
        // The tokenizer teardown cannot throw, so releasing it first keeps a
        // translator failure from leaving the vocabulary tables alive for the
        // rest of the session.
        inference->translation_tokenizer.reset();
        inference->translation.reset();
    } catch (...) {
        // Only memory exhaustion inside the translator's cache shrink reaches
        // here, after reset() has already dropped ownership. The stranded
        // Translation-tagged buffers are reclaimed when the session releases
        // the device, which it declares first and releases last, so no
        // resource outlives the session. The void C ABI cannot report a
        // failure and the pinned enum carries no unload stage that would log
        // a truthful sentence, which is why the record is dropped here.
        const std::exception_ptr dropped = std::current_exception();
        (void)dropped;
    }
}

bool manotete_inference_translate(manotete_inference *inference,
                                  const char *text, const char *target_language,
                                  const manotete_inference_term *terms,
                                  std::size_t term_count,
                                  bool (*cancelled)(void *userdata),
                                  void *cancelled_userdata, char **out_text) {
    try {
        if (out_text == nullptr) {
            manotete::inference::log_record(
                manotete_log_level::Warning,
                manotete_log_stage::TranslationRequestInvalid);

            return false;
        }

        *out_text = nullptr;

        if (inference == nullptr || inference->translation == nullptr ||
            inference->translation_tokenizer == nullptr || text == nullptr ||
            (term_count > 0 && terms == nullptr)) {
            manotete::inference::log_record(
                manotete_log_level::Warning,
                manotete_log_stage::TranslationRequestInvalid);

            return false;
        }

        if (manotete::inference::device_lost(*inference)) {
            return false;
        }

        std::vector<manotete::inference::translate::term_view> term_views;
        term_views.reserve(term_count);

        const std::span<const manotete_inference_term> term_cells{terms,
                                                                  term_count};

        for (const manotete_inference_term &term : term_cells) {
            term_views.push_back({
                .source = term.source.data(),
                .target = term.target.data(),
            });
        }

        const std::string result = inference->translation->translate(
            *inference->translation_tokenizer,
            manotete::inference::translate::translation_request{
                .text = text,
                .source_language = "",
                .target_language =
                    target_language != nullptr ? target_language : "",
            },
            term_views, nullptr, [cancelled, cancelled_userdata] {
                return cancelled != nullptr && cancelled(cancelled_userdata);
            });

        // The C ABI hands this buffer out for manotete_inference_free to
        // release across the module boundary.
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
        auto *raw = static_cast<char *>(std::malloc(result.size() + 1));

        if (raw == nullptr) {
            return false;
        }

        const std::span<char> output{raw, result.size() + 1};

        std::memcpy(output.data(), result.data(), result.size());
        output.subspan(result.size(), 1).front() = '\0';
        *out_text = output.data();
        return true;
    } catch (const manotete::inference::cancelled_error &) {
        manotete::inference::log_record(
            manotete_log_level::Info, manotete_log_stage::TranslationCancelled);

        return false;
    } catch (const std::invalid_argument &) {
        manotete::inference::log_record(
            manotete_log_level::Warning,
            manotete_log_stage::TranslationRequestInvalid);

        return false;
    } catch (const std::out_of_range &) {
        manotete::inference::log_record(
            manotete_log_level::Warning,
            manotete_log_stage::TranslationRequestInvalid);

        return false;
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        manotete_log_stage::TranslationFailed);

        return false;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        manotete_log_stage::TranslationFailed);

        return false;
    }
}
