/* Per-thread cancellation check consulted by the long model loading loops. */

#include "mano/inference/cancel.h"

namespace mano::inference {

namespace {

class cancel_registry {
  public:
    void install(cancel_callback callback, void *userdata) {
        callback_ = callback;
        userdata_ = userdata;
    }

    bool cancelled() const {
        return callback_ != nullptr && callback_(userdata_);
    }

  private:
    cancel_callback callback_ = nullptr;
    void *userdata_ = nullptr;
};

cancel_registry &registry() {
    thread_local cancel_registry instance;
    return instance;
}

} // namespace

void set_cancel_callback(cancel_callback callback, void *userdata) {
    registry().install(callback, userdata);
}

bool cancelled() { return registry().cancelled(); }

void check_cancelled() {
    if (cancelled()) {
        throw cancelled_error();
    }
}

} // namespace mano::inference
