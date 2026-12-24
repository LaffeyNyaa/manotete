#ifndef MANOTETE_INFERENCE_CANCEL_REGISTRY_H
#define MANOTETE_INFERENCE_CANCEL_REGISTRY_H

#include "manotete/inference/cancel.h"

namespace manotete::inference {
/// Holds the cancellation callback for the calling thread.
class cancel_registry {
  public:
    static cancel_registry &instance();

    /// @param callback Callback invoked to test cancellation, or null to clear.
    /// @param userdata Opaque value passed to `callback`.
    static void install(cancel_callback callback, void *userdata);

    /// @return True when the installed callback reports cancellation.
    [[nodiscard]] static bool cancelled();

    /// @throws cancelled_error when the installed callback reports
    /// cancellation.
    static void check();

  private:
    cancel_registry() = default;

    cancel_callback installed_callback_ = nullptr;
    void *installed_userdata_ = nullptr;
};
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_CANCEL_REGISTRY_H
