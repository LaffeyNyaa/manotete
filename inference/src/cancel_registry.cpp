#include "manotete/inference/cancel_registry.h"

namespace manotete::inference {
cancel_registry &cancel_registry::instance() {
    thread_local cancel_registry registry;
    return registry;
}

void cancel_registry::install(cancel_callback callback, void *userdata) {
    cancel_registry &registry = instance();
    registry.installed_callback_ = callback;
    registry.installed_userdata_ = userdata;
}

bool cancel_registry::cancelled() {
    const cancel_registry &registry = cancel_registry::instance();

    return registry.installed_callback_ != nullptr &&
           registry.installed_callback_(registry.installed_userdata_);
}

void cancel_registry::check() {
    if (cancel_registry::cancelled()) {
        throw cancelled_error();
    }
}
} // namespace manotete::inference
