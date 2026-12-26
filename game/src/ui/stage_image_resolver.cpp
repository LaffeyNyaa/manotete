#include "manotete/game/ui/stage_image_resolver.h"

#include <utility>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui::detail {
namespace {
/// Whether the image already carries everything a sprite box is sized by.
bool stage_image_ready(const stage_image &image) {
    return image.texture != engine::gpu::texture_none && image.width > 0.0F &&
           image.height > 0.0F;
}
} // namespace

bool stage_image_resolver::resolve(engine::gpu::renderer &gpu,
                                   engine::gpu::texture_id texture,
                                   stage_image &image) {
    if (texture == engine::gpu::texture_none) {
        image = {};
        return false;
    }

    if (image.texture == texture) {
        return stage_image_ready(image);
    }

    const std::pair<int, int> size = gpu.texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        image = {};
        return false;
    }

    image = {
        .texture = texture,
        .width = static_cast<float>(size.first),
        .height = static_cast<float>(size.second),
    };

    return true;
}
} // namespace manotete::game::ui::detail
