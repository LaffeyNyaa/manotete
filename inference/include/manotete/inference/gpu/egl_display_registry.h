#ifndef MANOTETE_INFERENCE_GPU_EGL_DISPLAY_REGISTRY_H
#define MANOTETE_INFERENCE_GPU_EGL_DISPLAY_REGISTRY_H

#include <cstddef>
#include <mutex>
#include <utility>
#include <vector>

#include <EGL/egl.h>

namespace manotete::inference::gpu {
/// Reference-counts EGL displays so one process initialises and terminates
/// each display exactly once across backend instances.
class egl_display_registry {
  public:
    static egl_display_registry &instance();

    /// @param display EGL display to initialise or add a user to.
    /// @return True when the display is usable.
    /// @throws std::bad_alloc when the user list grows.
    bool acquire(EGLDisplay display);

    /// @param display EGL display to release; ignores `EGL_NO_DISPLAY`.
    void release(EGLDisplay display);

  private:
    egl_display_registry() = default;

    std::mutex gate_;
    std::vector<std::pair<EGLDisplay, int>> users_;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_EGL_DISPLAY_REGISTRY_H
