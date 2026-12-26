#ifndef MANOTETE_GAME_UI_SCREEN_TYPES_H
#define MANOTETE_GAME_UI_SCREEN_TYPES_H

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The fixed areas of a page panel: the panel fill, the stroke inset a
/// scrolling region inside it draws in, and the padding inset the content
/// lays out in.
struct page_boxes {
    engine::ui::rect panel;
    engine::ui::rect scroll;
    engine::ui::rect content;
};

/// Lays out the page body as one inset panel. The gap below the header and the
/// content padding travel as a struct, so the two distances cannot trade
/// places at a call site.
struct page_insets {
    float gap = 0.0F;
    float padding = 0.0F;
};

/// The font size, box height and text padding of a button. Bundled because the
/// three numbers are all plain scalars that a positional call could hand over
/// in the wrong slots; height is ignored when only a width is measured.
struct button_metrics {
    int size = engine::ui::theme::body_size;
    float padding = 12.0F;
    float height = 36.0F;
};

/// An uploaded asset texture together with the size of its image.
struct image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    int width = 0;
    int height = 0;

    /// Width over height of the image; 1 when it has not decoded yet.
    [[nodiscard]] float aspect() const;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCREEN_TYPES_H
