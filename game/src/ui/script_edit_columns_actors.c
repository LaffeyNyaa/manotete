#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_actor_cards.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_editor_host.h"

uint64_t mano_script_edit_character_list_key(
    const char *first, size_t first_size,
    const mano_script_character_choice_list_t *choices) {
    const char *language = mano_locale_language(mano_locale_instance());

    uint64_t key =
        mano_hash_fnv1a_bytes(language, language != NULL ? strlen(language) : 0,
                              MANO_HASH_FNV1A_OFFSET);

    key = mano_hash_fnv1a_bytes(first, first_size, key);

    for (size_t i = 0; i < choices->count; ++i) {
        key = mano_hash_fnv1a_bytes(choices->items[i].id,
                                    strlen(choices->items[i].id), key);

        key = mano_hash_fnv1a_bytes(choices->items[i].name,
                                    strlen(choices->items[i].name), key);
    }

    return key;
}

mano_text_list_t mano_script_edit_character_list_options(
    const char *first, size_t first_size,
    const mano_script_character_choice_list_t *choices) {
    mano_text_list_t options;
    mano_text_list_init(&options);
    (void)mano_text_list_push(&options, first != NULL ? first : "", first_size);

    for (size_t i = 0; i < choices->count; ++i) {
        (void)mano_text_list_push(&options, choices->items[i].name,
                                  strlen(choices->items[i].name));
    }

    return options;
}

float mano_script_edit_actor_card_band_height(void) {
    return mano_script_actor_card_height() +
           MANO_SCRIPT_ACTOR_CARD_MARGIN_BOTTOM;
}

float mano_script_edit_add_actor_band_height(void) {
    return MANO_SCRIPT_ACTOR_ADD_BUTTON_MARGIN_TOP +
           MANO_SCRIPT_ACTOR_ADD_BUTTON_HEIGHT +
           MANO_SCRIPT_ACTOR_LEFT_PADDING_BOTTOM;
}

void mano_script_editor_host_draw_actors(const mano_script_editor_host_t *host,
                                         const mano_frame_t *frame,
                                         mano_rect_t view,
                                         const mano_script_state_t *state,
                                         float alpha, mano_rect_t content,
                                         float *y) {
    const mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_line_t *line = mano_script_editor_host_selected_line(host);

    *y += MANO_SCRIPT_EDIT_SECTION_MARGIN_TOP;
    const char *title = mano_script_tr("scriptSpeakers");

    const mano_rect_t title_box = {
        content.x,
        *y - MANO_SCRIPT_EDIT_SECTION_GLYPH_OFFSET,
        content.w,
        MANO_SCRIPT_EDIT_SECTION_HEIGHT,
    };

    (void)mano_script_edit_chrome_section_title(frame, title_box, title,
                                                strlen(title), alpha);

    *y += MANO_SCRIPT_EDIT_SECTION_LINE_HEIGHT +
          MANO_SCRIPT_EDIT_SECTION_MARGIN_BOTTOM;

    const size_t actors = line != NULL ? line->actors.count : 0;

    if (actors == 1 &&
        line->actors.items[0].position != MANO_SCRIPT_ACTOR_LONE_POSITION) {
        line->actors.items[0].position = MANO_SCRIPT_ACTOR_LONE_POSITION;
        mano_script_editor_host_save_script(host);
    }

    const mano_text_list_t *character_options =
        mano_script_actor_character_options(state, (mano_game_t *)game);

    const mano_text_list_t *position_options =
        mano_script_actor_position_options(state, actors);

    const char *field_keys[3] = {
        "scriptSpeakerCharacter",
        "scriptSpeakerExpression",
        "scriptSpeakerPosition",
    };

    const char *field_labels[3];
    float field_label_widths[3];

    const mano_text_style_t field_label_style = mano_make_text_style(
        14, mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_ACTOR_CARD_FIELD_HEIGHT,
        MANO_FONT_FACE_BODY);

    for (size_t i = 0; i < 3; ++i) {
        field_labels[i] = mano_script_tr(field_keys[i]);

        const float measured = mano_text_engine_measure(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            field_labels[i], strlen(field_labels[i]), &field_label_style);

        field_label_widths[i] = measured > MANO_SCRIPT_EDIT_LABEL_COLUMN
                                    ? measured
                                    : MANO_SCRIPT_EDIT_LABEL_COLUMN;
    }

    const char *remove_label = mano_script_tr("commonDelete");

    const mano_script_speaker_card_style_t style = {
        {field_labels[0], field_labels[1], field_labels[2]},
        {field_label_widths[0], field_label_widths[1], field_label_widths[2]},
        character_options,
        position_options,
        field_label_style,
        mano_make_text_style(
            MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_body_text, alpha),
            MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_ACTOR_CARD_HEADER_HEIGHT,
            MANO_FONT_FACE_TITLE),
        remove_label,
        mano_screen_button_width(frame, remove_label, strlen(remove_label),
                                 (mano_button_metrics_t){MANO_THEME_BODY_SIZE,
                                                         10.0F,
                                                         MANO_ROW_HEIGHT}),
        alpha,
        view,
    };

    if (actors > 0) {
        mano_script_actor_draw_speaker_cards((mano_game_t *)game, frame, state,
                                             line, actors, &style, content, y);
    }
}

static bool mano_script_edit_actor_list_push(mano_script_actor_list_t *list) {
    if (list->count >= list->capacity) {
        const size_t capacity = list->capacity == 0 ? 4U : list->capacity * 2U;

        mano_script_actor_t *items =
            realloc(list->items, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = capacity;
    }

    memset(&list->items[list->count], 0, sizeof(list->items[list->count]));
    ++list->count;
    return true;
}

void mano_script_editor_host_draw_add_actor(
    const mano_script_editor_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, float alpha,
    mano_script_edit_add_actor_place_t place) {
    const mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_line_t *line = mano_script_editor_host_selected_line(host);

    if (line == NULL || line->actors.count >= MANO_SCRIPT_ACTOR_LIMIT) {
        return;
    }

    const char *label = mano_script_tr("scriptSpeakerAdd");

    const float add_width = mano_screen_button_width(
        frame, label, strlen(label),
        (mano_button_metrics_t){MANO_THEME_BODY_SIZE,
                                MANO_SCRIPT_ACTOR_ADD_BUTTON_PADDING,
                                MANO_ROW_HEIGHT});

    const mano_rect_t box = {
        place.x,
        place.bottom - MANO_SCRIPT_ACTOR_LEFT_PADDING_BOTTOM -
            MANO_SCRIPT_ACTOR_ADD_BUTTON_HEIGHT,
        add_width < place.width ? add_width : place.width,
        MANO_SCRIPT_ACTOR_ADD_BUTTON_HEIGHT,
    };

    const mano_script_chrome_look_t look = {
        false,
        false,
        !mano_script_state_preview_active(state),
        MANO_THEME_BODY_SIZE,
    };

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("script-speaker-add", 18U), box, label,
            strlen(label), alpha, look)) {
        if (mano_script_edit_actor_list_push(&line->actors)) {
            if (line->actors.count == 2) {
                line->actors.items[line->actors.count - 1U].position =
                    line->actors.items[0].position == 2 ? 1 : 2;
            }

            mano_script_editor_host_save_script(host);
        }
    }

    (void)game;
}
