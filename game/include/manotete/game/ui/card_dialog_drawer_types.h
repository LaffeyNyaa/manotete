#ifndef MANO_GAME_UI_CARD_DIALOG_DRAWER_TYPES_H
#define MANO_GAME_UI_CARD_DIALOG_DRAWER_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/cards.h"

/// The separate text and control fades of a card dialog's body.
typedef struct mano_card_dialog_body_fade {
    float text_alpha;
    float control_opacity;
} mano_card_dialog_body_fade_t;

/// The three texts a card dialog shows; bundled so two adjacent strings cannot
/// trade places at a call site.
typedef struct mano_card_dialog_copy {
    const char *title;
    size_t title_size;
    const char *text;
    size_t text_size;
    const char *confirm;
    size_t confirm_size;
    bool danger;
} mano_card_dialog_copy_t;

#endif // MANO_GAME_UI_CARD_DIALOG_DRAWER_TYPES_H
