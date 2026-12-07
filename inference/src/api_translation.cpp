#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "mano/inference/api.h"
#include "mano/inference/cancel.h"
#include "mano/inference/log.h"
#include "mano/inference/session.h"
#include "mano/inference/text/tokenizer.h"
#include "mano/inference/translate/translator.h"

namespace {

void report_translation_attach(std::uint32_t resident) {
    if (resident == 0) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::TranslationGpuAttachFailed);

        return;
    }

    mano::inference::log_record(mano_log_level::Info,
                                mano_log_stage::TranslationGpuAttached,
                                static_cast<std::int64_t>(resident));
}

} // namespace

mano_inference *mano_inference_create_translation(
    const char *model_path, std::int32_t gpu_layers,
    bool (*cancelled)(void *userdata), void *cancelled_userdata) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (model_path == nullptr) {
            mano::inference::log_record(mano_log_level::Error,
                                        mano_log_stage::ModelPathMissing);

            return nullptr;
        }

        auto inference = std::make_unique<mano_inference>();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationLoading,
                                    model_path);

        auto model = std::make_unique<mano::inference::translate::translator>(
            model_path);

        auto vocab =
            std::make_unique<mano::inference::text::tokenizer>(model_path);

        mano::inference::check_cancelled();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationWeightsLoaded);

        inference->vram_budget =
            mano::inference::prepare_device(*inference, gpu_layers);

        if (gpu_layers != 0 && inference->gpu != nullptr &&
            inference->vram_budget != 0) {
            const std::uint32_t resident = model->gpu_attach(
                *inference->gpu,
                mano::inference::translation_plan(*inference, *model));

            mano::inference::check_cancelled();

            report_translation_attach(resident);
        }

        inference->translation = std::move(model);
        inference->translation_tokenizer = std::move(vocab);

        mano::inference::check_cancelled();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationModelReady);

        return inference.release();
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(
            mano_log_level::Info, mano_log_stage::TranslationLoadingCancelled);

        return nullptr;
    } catch (const std::exception &) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::TranslationLoadingFailed);

        return nullptr;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::TranslationLoadingFailed);

        return nullptr;
    }
}

bool mano_inference_load_translation(mano_inference *inference,
                                     const char *model_path,
                                     std::int32_t gpu_layers,
                                     bool (*cancelled)(void *userdata),
                                     void *cancelled_userdata) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (inference == nullptr || model_path == nullptr) {
            mano::inference::log_record(mano_log_level::Error,
                                        mano_log_stage::ModelPathMissing);

            return false;
        }

        if (inference->translation != nullptr) {
            return true;
        }

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationLoading,
                                    model_path);

        auto model = std::make_unique<mano::inference::translate::translator>(
            model_path);

        auto vocab =
            std::make_unique<mano::inference::text::tokenizer>(model_path);

        mano::inference::check_cancelled();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationWeightsLoaded);

        if (gpu_layers != 0 && inference->gpu != nullptr &&
            inference->vram_budget != 0) {
            const std::uint32_t resident = model->gpu_attach(
                *inference->gpu,
                mano::inference::translation_plan(*inference, *model));

            mano::inference::check_cancelled();

            report_translation_attach(resident);
        }

        inference->translation = std::move(model);
        inference->translation_tokenizer = std::move(vocab);

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationModelReady);

        return true;
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(
            mano_log_level::Info, mano_log_stage::TranslationLoadingCancelled);

        return false;
    } catch (const std::exception &) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::TranslationLoadingFailed);

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::TranslationLoadingFailed);

        return false;
    }
}

void mano_inference_unload_translation(mano_inference *inference) {
    try {
        if (inference == nullptr) {
            return;
        }

        inference->translation.reset();
        inference->translation_tokenizer.reset();
    } catch (...) {
    }
}

bool mano_inference_translate(mano_inference *inference, const char *text,
                              const char *target_language,
                              const mano_inference_term *terms,
                              std::size_t term_count,
                              bool (*cancelled)(void *userdata),
                              void *cancelled_userdata, char **out_text) {
    try {
        if (out_text == nullptr) {
            mano::inference::log_record(
                mano_log_level::Warning,
                mano_log_stage::TranslationRequestInvalid);

            return false;
        }

        *out_text = nullptr;

        if (inference == nullptr || inference->translation == nullptr ||
            inference->translation_tokenizer == nullptr || text == nullptr ||
            (term_count > 0 && terms == nullptr)) {
            mano::inference::log_record(
                mano_log_level::Warning,
                mano_log_stage::TranslationRequestInvalid);

            return false;
        }

        if (mano::inference::device_lost(*inference)) {
            return false;
        }

        std::vector<mano::inference::translate::term_view> term_views;
        term_views.reserve(term_count);

        for (std::size_t index = 0; index < term_count; ++index) {
            term_views.push_back({terms[index].source, terms[index].target});
        }

        const std::string result = inference->translation->translate(
            *inference->translation_tokenizer, text, "",
            target_language != nullptr ? target_language : "", term_views,
            nullptr, [cancelled, cancelled_userdata] {
                return cancelled != nullptr && cancelled(cancelled_userdata);
            });

        auto *output = static_cast<char *>(std::malloc(result.size() + 1));

        if (output == nullptr) {
            return false;
        }

        std::memcpy(output, result.data(), result.size());
        output[result.size()] = '\0';
        *out_text = output;
        return true;
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::TranslationCancelled);

        return false;
    } catch (const std::invalid_argument &) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::TranslationRequestInvalid);

        return false;
    } catch (const std::out_of_range &) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::TranslationRequestInvalid);

        return false;
    } catch (const std::exception &) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::TranslationFailed);

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::TranslationFailed);

        return false;
    }
}
