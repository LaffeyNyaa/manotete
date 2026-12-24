#include "manotete/inference/gpu/egl_display_registry.h"

#include <cstddef>
#include <iterator>
#include <mutex>
#include <utility>

namespace manotete::inference::gpu {
egl_display_registry &egl_display_registry::instance() {
    static egl_display_registry registry;
    return registry;
}

bool egl_display_registry::acquire(EGLDisplay display) {
    const std::lock_guard<std::mutex> lock(gate_);

    for (std::pair<EGLDisplay, int> &entry : users_) {
        if (entry.first != display) {
            continue;
        }

        ++entry.second;
        return true;
    }

    if (!eglInitialize(display, nullptr, nullptr)) {
        return false;
    }

    users_.emplace_back(display, 1);
    return true;
}

void egl_display_registry::release(EGLDisplay display) {
    if (display == EGL_NO_DISPLAY) {
        return;
    }

    const std::lock_guard<std::mutex> lock(gate_);

    for (std::size_t i = 0; i < users_.size(); ++i) {
        std::pair<EGLDisplay, int> &entry = users_.at(i);

        if (entry.first != display) {
            continue;
        }

        if (--entry.second != 0) {
            return;
        }

        users_.erase(users_.begin() + static_cast<std::ptrdiff_t>(i));

        eglTerminate(display);
        return;
    }
}
} // namespace manotete::inference::gpu
