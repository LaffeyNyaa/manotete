#include <memory>

#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/gl_backend.h"

namespace manotete::engine::gpu {
std::unique_ptr<backend> create_backend() {
    return std::make_unique<detail::gl_backend>();
}
} // namespace manotete::engine::gpu
