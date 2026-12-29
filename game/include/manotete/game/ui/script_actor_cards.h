#ifndef MANO_GAME_UI_SCRIPT_ACTOR_CARDS_H
#define MANO_GAME_UI_SCRIPT_ACTOR_CARDS_H

#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_script_line mano_script_line_t;

#define MANO_SCRIPT_ACTOR_LABEL_GAP 8.0F
#define MANO_SCRIPT_ACTOR_CARD_PADDING_X 12.0F
#define MANO_SCRIPT_ACTOR_CARD_PADDING_TOP 10.0F
#define MANO_SCRIPT_ACTOR_CARD_PADDING_BOTTOM 12.0F
#define MANO_SCRIPT_ACTOR_CARD_HEADER_HEIGHT 38.0F
#define MANO_SCRIPT_ACTOR_CARD_HEADER_GAP 8.0F
#define MANO_SCRIPT_ACTOR_CARD_FIELD_HEIGHT 37.5F
#define MANO_SCRIPT_ACTOR_CARD_FIELD_GAP 6.0F
#define MANO_SCRIPT_ACTOR_CARD_MARGIN_BOTTOM 12.0F
#define MANO_SCRIPT_ACTOR_ADD_BUTTON_PADDING 14.0F
#define MANO_SCRIPT_ACTOR_ADD_BUTTON_HEIGHT 36.0F
#define MANO_SCRIPT_ACTOR_ADD_BUTTON_MARGIN_TOP 8.0F
#define MANO_SCRIPT_ACTOR_LEFT_PADDING_BOTTOM 14.0F
#define MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT 8U
#define MANO_SCRIPT_ACTOR_LONE_POSITION 0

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

/// @return Height one speaker card occupies, without the gap below it.
float mano_script_actor_card_height(void);

/// The character labels of the speaker card dropdowns, cached per cast.
/// @return Borrowed list, valid until the next change of cast or language.
const mano_text_list_t *
mano_script_actor_character_options(mano_script_state_t *view,
                                    mano_game_t *game);

/// The position labels the current number of speakers offers.
const mano_text_list_t *
mano_script_actor_position_options(mano_script_state_t *view, size_t actors);

/// Draws one line's speaker cards, advancing the column cursor in `y`.
void mano_script_actor_draw_speaker_cards(
    mano_game_t *game, mano_frame_t *frame, mano_script_state_t *state,
    mano_script_line_t *line, size_t actors,
    const mano_script_speaker_card_style_t *style, mano_rect_t content,
    float *y);

#endif // MANO_GAME_UI_SCRIPT_ACTOR_CARDS_H
