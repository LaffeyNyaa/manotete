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

#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::inference {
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

    forward_log(level, stage, first, second, third, message);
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
