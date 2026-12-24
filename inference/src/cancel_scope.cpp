#include "manotete/inference/cancel_scope.h"

#include "manotete/inference/cancel_registry.h"

namespace manotete::inference {
cancel_scope::cancel_scope(bool (*callback)(void *), void *userdata) {
    cancel_registry::install(callback, userdata);
}

cancel_scope::~cancel_scope() { cancel_registry::install(nullptr, nullptr); }
} // namespace manotete::inference
