#include "manotete/inference/cancel.h"

namespace manotete::inference {
namespace {
struct cancel_registry {
    void install(cancel_callback callback, void *userdata) {
        installed_callback = callback;
        installed_userdata = userdata;
    }

    [[nodiscard]] bool cancelled() const {
        return installed_callback != nullptr &&
               installed_callback(installed_userdata);
    }

    cancel_callback installed_callback = nullptr;
    void *installed_userdata = nullptr;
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
} // namespace manotete::inference
