#ifndef MANOTETE_ENGINE_PLATFORM_KEYBOARD_PROBE_H
#define MANOTETE_ENGINE_PLATFORM_KEYBOARD_PROBE_H

#include <memory>

namespace manotete::engine::platform::detail {
/// Caches the on-screen keyboard height because reading it crosses into the
/// activity's Java layer, which is too expensive to repeat every frame. The
/// probe is process-wide state, so it lives in a small state class reached
/// through `instance` rather than as a bare static.
class keyboard_probe {
  public:
    keyboard_probe();
    ~keyboard_probe();
    keyboard_probe(const keyboard_probe &) = delete;
    keyboard_probe &operator=(const keyboard_probe &) = delete;
    keyboard_probe(keyboard_probe &&) = delete;
    keyboard_probe &operator=(keyboard_probe &&) = delete;

    /// @return The process-wide probe every caller shares.
    static keyboard_probe &instance();

    /// Re-reads the height at most once per `50` ms, because each miss costs a
    /// walk through the activity's Java layer.
    /// @return Height of the on-screen keyboard in window pixels, zero when it
    /// is hidden or the platform never reports one.
    int height();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform::detail

#endif // MANOTETE_ENGINE_PLATFORM_KEYBOARD_PROBE_H
