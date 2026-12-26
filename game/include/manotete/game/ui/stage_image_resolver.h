#ifndef MANOTETE_GAME_UI_STAGE_IMAGE_RESOLVER_H
#define MANOTETE_GAME_UI_STAGE_IMAGE_RESOLVER_H

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui::detail {
/// Fills one stage image from the texture it resolved to, so the editors and
/// the played stage size a sprite from its real pixel dimensions.
struct stage_image_resolver {
    /// Resolves `texture` into `image` and reports whether the image may be
    /// drawn; a texture that is missing or not resident leaves `image` empty.
    /// @throws std::bad_alloc when the backend allocates its size record.
    static bool resolve(engine::gpu::renderer &gpu,
                        engine::gpu::texture_id texture, stage_image &image);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_STAGE_IMAGE_RESOLVER_H
