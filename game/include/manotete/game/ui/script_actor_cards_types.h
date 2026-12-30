#ifndef MANO_GAME_UI_SCRIPT_ACTOR_CARDS_TYPES_H
#define MANO_GAME_UI_SCRIPT_ACTOR_CARDS_TYPES_H

#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"

typedef struct mano_game mano_game_t;

typedef struct mano_script_state mano_script_state_t;

typedef struct mano_script_line mano_script_line_t;

/// Which dropdown of a speaker card is drawn: the field index and how many
/// actors stand on the line, which together decide its options.
typedef struct mano_script_actor_field_place {
    size_t field;
    size_t actors;
} mano_script_actor_field_place_t;

/// Everything one speaker card needs that is measured once per column draw.
typedef struct mano_script_speaker_card_style {
    const char *field_labels[3];
    float field_label_widths[3];
    const mano_text_list_t *character_options;
    const mano_text_list_t *position_options;
    mano_text_style_t field_label_style;
    mano_text_style_t title_style;
    const char *remove_label;
    float remove_width;
    float alpha;
    mano_rect_t view;
} mano_script_speaker_card_style_t;

#endif // MANO_GAME_UI_SCRIPT_ACTOR_CARDS_TYPES_H
