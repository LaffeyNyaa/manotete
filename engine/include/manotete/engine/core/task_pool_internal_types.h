#ifndef MANOTETE_ENGINE_CORE_TASK_POOL_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_CORE_TASK_POOL_INTERNAL_TYPES_H

#include <string_view>

#include "manotete/engine/core/task_pool.h"

namespace manotete::engine::core {
/// One queued job together with the handler that runs when the pool is torn
/// down before the job started.
struct task_node {
    task_pool::job work;
    task_pool::job discard;
};

/// One job's two failure lines: the key that carries the exception text and
/// the key kept for anything that is not an exception. Bundled so the pair can
/// never be handed over in the wrong order.
struct guard_keys {
    std::string_view failed;
    std::string_view unknown;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_TASK_POOL_INTERNAL_TYPES_H
