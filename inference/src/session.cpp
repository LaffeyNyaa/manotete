#include "manotete/inference/session.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/gpu/vram.h"
#include "manotete/inference/log.h"

namespace manotete::inference {

namespace {

std::uint64_t speaker_hash(const void *data, std::size_t size) {
    const unsigned char *cursor = static_cast<const unsigned char *>(data);
    std::uint64_t hash = 1469598103934665603ULL;

    while (size >= sizeof(std::uint64_t)) {
        std::uint64_t word;
        std::memcpy(&word, cursor, sizeof(word));
        hash = (hash ^ word) * 1099511628211ULL;
        cursor += sizeof(std::uint64_t);
        size -= sizeof(std::uint64_t);
    }

    for (std::size_t index = 0; index < size; ++index) {
        hash = (hash ^ cursor[index]) * 1099511628211ULL;
    }

    return hash;
}

const manotete_inference_speaker *
speaker_find(const manotete_inference &inference, std::uint64_t hash) {
    for (const manotete_inference_speaker &speaker : inference.speakers) {
        if (speaker.hash == hash && !speaker.embedding.empty()) {
            return &speaker;
        }
    }

    return nullptr;
}

manotete_inference_speaker *speaker_reserve(manotete_inference &inference) {
    manotete_inference_speaker &speaker =
        inference.speakers[inference.speaker_cursor];

    inference.speaker_cursor = (inference.speaker_cursor + 1) %
                               manotete::inference::speaker_cache_size;

    speaker.embedding.clear();
    speaker.hash = 0;
    return &speaker;
}

} // namespace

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

std::optional<std::vector<float>>
speaker_embedding(manotete_inference &inference, const void *speaker_data,
                  std::size_t speaker_size, bool (*cancelled)(void *userdata),
                  void *cancelled_userdata) {
    const std::uint64_t hash = speaker_hash(speaker_data, speaker_size);

    {
        const std::lock_guard lock(inference.speaker_mutex);

        if (const manotete_inference_speaker *cached =
                speaker_find(inference, hash)) {
            return cached->embedding;
        }
    }

    if (cancelled != nullptr && cancelled(cancelled_userdata)) {
        return std::nullopt;
    }

    const std::uint64_t encode_started = now_ms();

    std::vector<float> embedding = inference.tts->encode_speaker(
        std::span(static_cast<const std::byte *>(speaker_data), speaker_size));

    log_elapsed(manotete_log_level::Info,
                manotete_log_stage::SpeakerEmbeddingElapsed, encode_started);

    if (cancelled != nullptr && cancelled(cancelled_userdata)) {
        return std::nullopt;
    }

    const std::lock_guard lock(inference.speaker_mutex);

    if (const manotete_inference_speaker *cached =
            speaker_find(inference, hash)) {
        return cached->embedding;
    }

    manotete_inference_speaker *entry = speaker_reserve(inference);

    entry->embedding = std::move(embedding);
    entry->hash = hash;
    return entry->embedding;
}

void speaker_inject(manotete_inference &inference, const float *embedding,
                    std::size_t float_count, const void *speaker_data,
                    std::size_t speaker_size) {
    const std::lock_guard lock(inference.speaker_mutex);
    manotete_inference_speaker *entry = speaker_reserve(inference);
    entry->embedding.assign(embedding, embedding + float_count);
    entry->hash = speaker_hash(speaker_data, speaker_size);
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
