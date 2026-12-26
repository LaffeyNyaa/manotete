#include <memory>

#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/d3d11_backend.h"

namespace manotete::engine::gpu {
std::unique_ptr<backend> create_backend() {
    return std::make_unique<detail::d3d11_backend>();
}
} // namespace manotete::engine::gpu
