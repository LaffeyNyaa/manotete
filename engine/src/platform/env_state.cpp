#include "manotete/engine/platform/env_state.h"

#include <mutex>

namespace manotete::engine::platform::detail {
env_state &env_state::instance() {
    static env_state state;
    return state;
}

std::mutex &env_state::gate() { return gate_lock_; }
} // namespace manotete::engine::platform::detail
