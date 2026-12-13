#include "manotete/engine/inference/module_abi.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::inference::detail {
void copy_term_text(std::span<char> destination, const std::string &text) {
    const std::size_t length = std::min(text.size(), destination.size() - 1);

    std::memcpy(destination.data(), text.data(), length);
    destination[length] = '\0';
}

void log_trampoline([[maybe_unused]] void *userdata, manotete_log_level level,
                    manotete_log_stage stage, std::int64_t first,
                    std::int64_t second, std::int64_t third, const char *text) {
    forward_log(level, stage, first, second, third, text);
}

bool cancel_trampoline(void *userdata) {
    const auto *cancelled =
        static_cast<const std::function<bool()> *>(userdata);

    return cancelled != nullptr ? (*cancelled)() : false;
}

void *cancel_userdata(const std::function<bool()> &cancelled) {
    return const_cast<std::function<bool()> *>(&cancelled);
}

std::string locate(const char *relative) {
    const char *base = SDL_GetBasePath();

    if (base == nullptr) {
        return {};
    }

    std::string candidate = platform::file::join(base, relative);

    if (!platform::file::exists(candidate)) {
        return {};
    }

    return candidate;
}
} // namespace manotete::engine::inference::detail
