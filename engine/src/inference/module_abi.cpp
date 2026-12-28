#include "manotete/engine/inference/module_abi.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::inference {
namespace {
core::log_level to_core_level(manotete_log_level level) {
    switch (level) {
    case manotete_log_level::Info:
        return core::log_level::Info;
    case manotete_log_level::Warning:
        return core::log_level::Warning;
    default:
        return core::log_level::Error;
    }
}
} // namespace

void module_abi::forward_log(manotete_log_level level, manotete_log_stage stage,
                             std::int64_t first, std::int64_t second,
                             std::int64_t third, std::string_view text) {
    const core::log_level severity = to_core_level(level);
    const std::string_view key = log_stage_key(stage);

    switch (stage) {
    case manotete_log_stage::GgufParsed:
    case manotete_log_stage::TranslationLoading:
        core::log_message(severity, key, text);
        break;

    case manotete_log_stage::TranslationGpuAttached:
    case manotete_log_stage::VramBudget:
        core::log_message(severity, key, static_cast<long long>(first));
        break;

    case manotete_log_stage::ArenaOverflow:
        core::log_message(severity, key, static_cast<long long>(first),
                          static_cast<long long>(second),
                          static_cast<long long>(third));

        break;

    case manotete_log_stage::DeviceLost:
        core::log_message(core::log_level::Error, key);
        break;
    case manotete_log_stage::ModelPathMissing:
    case manotete_log_stage::TranslationWeightsLoaded:
    case manotete_log_stage::TranslationModelReady:
    case manotete_log_stage::TranslationLoadingCancelled:
    case manotete_log_stage::TranslationLoadingFailed:
    case manotete_log_stage::GpuAttachError:
    case manotete_log_stage::TranslationCancelled:
    case manotete_log_stage::TranslationFailed:
    case manotete_log_stage::TranslationRequestInvalid:
    case manotete_log_stage::TranslationGpuAttachFailed:
    case manotete_log_stage::GpuDeviceCreateFailed:
        core::log_message(severity, key);
        break;
    }
}

void module_abi::copy_term_text(std::span<char> destination,
                                const std::string &text) {
    const std::size_t length = std::min(text.size(), destination.size() - 1);
    std::memcpy(destination.data(), text.data(), length);
    destination.subspan(length, 1).front() = '\0';
}

void module_abi::log_trampoline([[maybe_unused]] void *userdata,
                                manotete_log_level level,
                                manotete_log_stage stage, std::int64_t first,
                                std::int64_t second, std::int64_t third,
                                const char *text) {
    const std::string_view message =
        text != nullptr ? std::string_view{text} : std::string_view{};

    module_abi::forward_log(level, stage, first, second, third, message);
}

bool module_abi::cancel_trampoline(void *userdata) {
    const auto *cancelled =
        static_cast<const std::function<bool()> *>(userdata);

    if (cancelled == nullptr) {
        return false;
    }

    try {
        return (*cancelled)();
    } catch (...) {
        return false;
    }
}

void *module_abi::cancel_userdata(std::function<bool()> &cancelled) {
    return &cancelled;
}

std::string module_abi::locate(std::string_view relative) {
    const char *base = SDL_GetBasePath();

    if (base == nullptr) {
        return {};
    }

    std::string candidate =
        platform::file::join({.directory = base, .name = relative});

    if (!platform::file::file_io::exists(candidate)) {
        return {};
    }

    return candidate;
}
} // namespace manotete::engine::inference
