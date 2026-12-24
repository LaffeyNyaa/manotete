#include "manotete/inference/session.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/gpu/vram.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/translator.h"

struct manotete_inference::impl {
    std::unique_ptr<manotete::inference::gpu::device> gpu;
    std::unique_ptr<manotete::inference::translate::translator> translation;
    std::unique_ptr<manotete::inference::text::tokenizer> translation_tokenizer;
    std::unique_ptr<manotete::inference::translate::translator> pending_model;
    std::unique_ptr<manotete::inference::text::tokenizer> pending_vocab;
    std::size_t vram_budget = 0;
    bool gpu_lost_reported = false;
};

manotete_inference::manotete_inference() : impl_(std::make_unique<impl>()) {}

manotete_inference::~manotete_inference() = default;

bool manotete_inference::device_lost() {
    if (!impl_->gpu || !impl_->gpu->lost()) {
        return false;
    }

    if (!impl_->gpu_lost_reported) {
        impl_->gpu_lost_reported = true;

        manotete::inference::log_sink::record(manotete_log_level::Error,
                                              manotete_log_stage::DeviceLost);
    }

    return true;
}

std::size_t manotete_inference::prepare_device(std::int32_t gpu_layers) {
    const std::optional<manotete::inference::gpu::vram> probed =
        manotete::inference::gpu::vram_probe::probe();

    if (gpu_layers != 0) {
        try {
            impl_->gpu = std::make_unique<manotete::inference::gpu::device>();
        } catch (const std::exception &) {
            manotete::inference::log_sink::record(
                manotete_log_level::Warning,
                manotete_log_stage::GpuDeviceCreateFailed);
        }
    }

    std::size_t budget =
        probed ? manotete::inference::gpu::vram_usable(*probed) : 0;

    if (!probed && impl_->gpu) {
        const std::size_t total = impl_->gpu->adapter_total_bytes();

        budget = total > manotete::inference::gpu::reserve_bytes
                     ? total - manotete::inference::gpu::reserve_bytes
                     : 0;
    }

    manotete::inference::log_sink::record(manotete_log_level::Info,
                                          manotete_log_stage::VramBudget,
                                          static_cast<std::int64_t>(budget));

    impl_->vram_budget = budget;
    return budget;
}

std::uint32_t manotete_inference::translation_plan(
    const manotete::inference::translate::translator &model) const {
    const std::size_t fixed = model.gpu_fixed_bytes();

    const std::size_t used = impl_->gpu ? impl_->gpu->allocated_bytes() : 0;

    const std::size_t available =
        impl_->vram_budget > used ? impl_->vram_budget - used : 0;

    const std::size_t reserve =
        fixed + manotete::inference::translation_compute_bytes;

    if (available <= reserve) {
        return 0;
    }

    return static_cast<std::uint32_t>(
        model.gpu_plan_layers(available - reserve, nullptr));
}

void manotete_inference::load_translation_weights(std::string_view path) {
    manotete::inference::log_sink::record(
        manotete_log_level::Info, manotete_log_stage::TranslationLoading, path);

    impl_->pending_model =
        std::make_unique<manotete::inference::translate::translator>(path);

    impl_->pending_vocab =
        std::make_unique<manotete::inference::text::tokenizer>(path);

    manotete::inference::cancel_registry::check();

    manotete::inference::log_sink::record(
        manotete_log_level::Info, manotete_log_stage::TranslationWeightsLoaded);
}

void manotete_inference::attach_translation(std::int32_t gpu_layers) {
    if (gpu_layers != 0 && impl_->gpu != nullptr && impl_->vram_budget != 0) {
        const std::uint32_t resident = impl_->pending_model->gpu_attach(
            *impl_->gpu, translation_plan(*impl_->pending_model));

        manotete::inference::cancel_registry::check();

        if (resident == 0) {
            manotete::inference::log_sink::record(
                manotete_log_level::Warning,
                manotete_log_stage::TranslationGpuAttachFailed);
        } else {
            manotete::inference::log_sink::record(
                manotete_log_level::Info,
                manotete_log_stage::TranslationGpuAttached,
                static_cast<std::int64_t>(resident));
        }
    }

    impl_->translation = std::move(impl_->pending_model);
    impl_->translation_tokenizer = std::move(impl_->pending_vocab);
}

void manotete_inference::finish_translation_load() {
    manotete::inference::cancel_registry::check();

    manotete::inference::log_sink::record(
        manotete_log_level::Info, manotete_log_stage::TranslationModelReady);
}

void manotete_inference::unload_translation() {
    // The tokenizer teardown cannot throw, so releasing it first keeps a
    // translator failure from leaving the vocabulary tables alive for the
    // rest of the session.
    impl_->translation_tokenizer.reset();
    impl_->translation.reset();
}

bool manotete_inference::has_translation() const {
    return impl_->translation != nullptr;
}

bool manotete_inference::has_translation_tokenizer() const {
    return impl_->translation_tokenizer != nullptr;
}

manotete::inference::translate::translator &manotete_inference::translation() {
    return *impl_->translation;
}

manotete::inference::text::tokenizer &
manotete_inference::translation_tokenizer() {
    return *impl_->translation_tokenizer;
}
