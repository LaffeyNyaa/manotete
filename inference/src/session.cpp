#include "manotete/inference/session.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/gpu/vram.h"
#include "manotete/inference/log.h"

namespace manotete::inference {
bool device_lost(manotete_inference &inference) {
    if (!inference.gpu || !inference.gpu->lost()) {
        return false;
    }

    if (!inference.gpu_lost_reported) {
        inference.gpu_lost_reported = true;

        log_record(manotete_log_level::Error, manotete_log_stage::DeviceLost);
    }

    return true;
}

std::size_t prepare_device(manotete_inference &inference,
                           std::int32_t gpu_layers) {
    const std::optional<gpu::vram> probed = gpu::probe_vram();

    if (gpu_layers != 0) {
        try {
            inference.gpu = std::make_unique<gpu::device>();
        } catch (const std::exception &) {
            log_record(manotete_log_level::Warning,
                       manotete_log_stage::GpuDeviceCreateFailed);
        }
    }

    std::size_t budget = probed ? gpu::vram_usable(*probed) : 0;

    if (!probed && inference.gpu) {
        const std::size_t total = inference.gpu->adapter_total_bytes();

        budget = total > gpu::reserve_bytes ? total - gpu::reserve_bytes : 0;
    }

    log_record(manotete_log_level::Info, manotete_log_stage::VramBudget,
               static_cast<std::int64_t>(budget));

    return budget;
}

std::uint32_t translation_plan(const manotete_inference &inference,
                               const translate::translator &model) {
    const std::size_t fixed = model.gpu_fixed_bytes();

    const std::size_t used =
        inference.gpu ? inference.gpu->allocated_bytes() : 0;

    const std::size_t available =
        inference.vram_budget > used ? inference.vram_budget - used : 0;

    const std::size_t reserve = fixed + translation_compute_bytes;

    if (available <= reserve) {
        return 0;
    }

    return static_cast<std::uint32_t>(
        model.gpu_plan_layers(available - reserve, nullptr));
}
} // namespace manotete::inference
