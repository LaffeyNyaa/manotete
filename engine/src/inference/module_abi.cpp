#include "manotete/engine/inference/module_abi.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

namespace manotete::engine::inference::detail {

void copy_term_text(char (&destination)[256], const std::string &text) {
    const std::size_t length = std::min(text.size(), sizeof(destination) - 1);

    std::memcpy(destination, text.data(), length);
    destination[length] = '\0';
}

void log_trampoline(void *, manotete_log_level level, manotete_log_stage stage,
                    std::int64_t first, std::int64_t second, std::int64_t third,
                    const char *text) {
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

void chunk_trampoline(void *userdata, const float *samples,
                      std::size_t frame_count, std::int32_t sample_rate) {
    const auto *on_chunk = static_cast<const chunk_handler *>(userdata);

    if (on_chunk != nullptr) {
        (*on_chunk)(samples, frame_count, sample_rate);
    }
}

void *chunk_userdata(const chunk_handler &on_chunk) {
    return const_cast<chunk_handler *>(&on_chunk);
}

std::string locate(const char *relative) {
    const char *base = SDL_GetBasePath();

    if (base == nullptr) {
        return {};
    }

    const std::string candidate = platform::file::join(base, relative);

    if (!platform::file::exists(candidate)) {
        return {};
    }

    return candidate;
}

std::string digest_memo_directory() {
    const std::string user = platform::pref_directory();

    if (user.empty()) {
        return {};
    }

    return platform::file::join(user, "cache/digests");
}

} // namespace manotete::engine::inference::detail
