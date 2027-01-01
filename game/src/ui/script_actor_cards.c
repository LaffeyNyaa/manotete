#include "manotete/game/ui/script_actor_cards.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_editor_host.h"

typedef struct mano_script_actor_pick {
    mano_game_t *game;
    size_t row;
    size_t field;
} mano_script_actor_pick_t;

void mano_script_character_choice_list_destroy(
    mano_script_character_choice_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i].id);
        free(list->items[i].name);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

mano_status_t mano_script_character_choice_list_push(
    mano_script_character_choice_list_t *list, const char *id, size_t id_size,
    const char *name, size_t name_size) {
    if (list == NULL || (id == NULL && id_size != 0) ||
        (name == NULL && name_size != 0)) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        const size_t capacity = list->capacity == 0 ? 8 : list->capacity * 2;

        mano_script_character_choice_t *items =
            realloc(list->items, capacity * sizeof(*items));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = capacity;
    }

    char *id_copy = mano_script_strdup(id, id_size);
    char *name_copy = mano_script_strdup(name, name_size);

    if (id_copy == NULL || name_copy == NULL) {
        free(id_copy);
        free(name_copy);
        return MANO_ERR_ALLOC;
    }

    list->items[list->count].id = id_copy;
    list->items[list->count].name = name_copy;
    ++list->count;
    return MANO_OK;
}

float mano_script_actor_card_height(void) {
    return MANO_SCRIPT_ACTOR_CARD_PADDING_TOP +
           MANO_SCRIPT_ACTOR_CARD_PADDING_BOTTOM +
           MANO_SCRIPT_ACTOR_CARD_HEADER_HEIGHT +
           MANO_SCRIPT_ACTOR_CARD_HEADER_GAP + (MANO_THEME_STROKE * 2.0F) +
           ((float)MANO_SCRIPT_EDIT_ACTOR_FIELDS *
            MANO_SCRIPT_ACTOR_CARD_FIELD_HEIGHT) +
           ((float)(MANO_SCRIPT_EDIT_ACTOR_FIELDS - 1U) *
            MANO_SCRIPT_ACTOR_CARD_FIELD_GAP);
}

const mano_text_list_t *
mano_script_actor_character_options(const mano_script_state_t *view,
                                    const mano_game_t *game) {
    mano_script_character_choice_list_t choices =
        mano_script_editor_host_character_choices(mano_game_script_ui(game));

    const char *first = mano_script_tr("scriptSelectCharacter");

    const uint64_t key =
        mano_script_edit_character_list_key(first, strlen(first), &choices);

    mano_script_actor_options_t *lists = mano_script_state_actor_options(view);

    if (lists->characters.count == 0 || lists->characters_key != key) {
        mano_text_list_destroy(&lists->characters);

        lists->characters = mano_script_edit_character_list_options(
            first, strlen(first), &choices);

        lists->characters_key = key;
    }

    mano_script_character_choice_list_destroy(&choices);
    return &lists->characters;
}

const mano_text_list_t *
mano_script_actor_position_options(const mano_script_state_t *view,
                                   size_t actors) {
    const char *language = mano_locale_language(mano_locale_instance());

    uint64_t key =
        language != NULL ? mano_hash_fnv1a(language) : MANO_HASH_FNV1A_OFFSET;

    key = mano_hash_fnv1a_bytes(&actors, sizeof(actors), key);

    mano_script_actor_options_t *lists = mano_script_state_actor_options(view);

    if (lists->positions.count == 0 || lists->positions_key != key) {
        mano_text_list_destroy(&lists->positions);
        mano_text_list_init(&lists->positions);

        if (actors <= 1) {
            const char *center = mano_script_tr("scriptSpeakerCenter");
            mano_text_list_push(&lists->positions, center, strlen(center));
        } else if (actors == 2) {
            const char *left = mano_script_tr("scriptSpeakerLeft");
            const char *right = mano_script_tr("scriptSpeakerRight");
            mano_text_list_push(&lists->positions, left, strlen(left));
            mano_text_list_push(&lists->positions, right, strlen(right));
        } else {
            const char *center = mano_script_tr("scriptSpeakerCenter");
            const char *left = mano_script_tr("scriptSpeakerLeft");
            const char *right = mano_script_tr("scriptSpeakerRight");
            mano_text_list_push(&lists->positions, center, strlen(center));
            mano_text_list_push(&lists->positions, left, strlen(left));
            mano_text_list_push(&lists->positions, right, strlen(right));
        }

        lists->positions_key = key;
    }

    return &lists->positions;
}

static const mano_text_list_t *
mano_script_actor_expression_options(const mano_script_state_t *view,
                                     const mano_game_t *game,
                                     const char *character_id) {
    mano_script_actor_options_t *lists = mano_script_state_actor_options(view);

    if (character_id == NULL || character_id[0] == '\0') {
        return &lists->no_expressions;
    }

    mano_text_list_t names = mano_script_editor_host_expression_choices(
        mano_game_script_ui(game), character_id, strlen(character_id));

    const char *language = mano_locale_language(mano_locale_instance());

    uint64_t key =
        language != NULL ? mano_hash_fnv1a(language) : MANO_HASH_FNV1A_OFFSET;

    key = mano_hash_fnv1a_bytes(character_id, strlen(character_id), key);

    for (size_t i = 0; i < names.count; ++i) {
        key =
            mano_hash_fnv1a_bytes(names.items[i], strlen(names.items[i]), key);
    }

    for (size_t i = 0; i < lists->expression_count; ++i) {
        if (lists->expressions[i].key == key) {
            mano_text_list_destroy(&names);
            return &lists->expressions[i].labels;
        }
    }

    size_t slot = lists->expression_count;

    if (slot < MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT) {
        if (lists->expression_capacity <= slot) {
            const size_t capacity =
                lists->expression_capacity == 0
                    ? MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT
                    : lists->expression_capacity * 2;

            void *block = realloc(lists->expressions,
                                  capacity * sizeof(*lists->expressions));

            if (block == NULL) {
                mano_text_list_destroy(&names);
                return &lists->no_expressions;
            }

            lists->expressions = block;
            lists->expression_capacity = capacity;
        }

        lists->expressions[slot].key = key;
        lists->expressions[slot].labels = names;
        ++lists->expression_count;
        return &lists->expressions[slot].labels;
    }

    slot = lists->expression_turn % MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT;
    mano_text_list_destroy(&lists->expressions[slot].labels);
    lists->expressions[slot].key = key;
    lists->expressions[slot].labels = names;

    lists->expression_turn =
        (slot + 1U) % MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT;

    return &lists->expressions[slot].labels;
}

static int
mano_script_actor_field_selected(const mano_game_t *game,
                                 const mano_script_actor_t *actor,
                                 const mano_script_actor_field_place_t *place,
                                 const mano_text_list_t **expressions) {
    *expressions = NULL;

    if (place->field == 0) {
        mano_script_character_choice_list_t choices =
            mano_script_editor_host_character_choices(
                mano_game_script_ui(game));

        int selected = 0;

        for (size_t i = 0; i < choices.count; ++i) {
            if (actor->character_id != NULL &&
                strcmp(choices.items[i].id, actor->character_id) == 0) {
                selected = (int)i + 1;
                break;
            }
        }

        mano_script_character_choice_list_destroy(&choices);
        return selected;
    }

    if (place->field == 1) {
        *expressions = mano_script_actor_expression_options(
            mano_game_script_view(game), game, actor->character_id);

        int selected = 0;

        for (size_t i = 0; i < (*expressions)->count; ++i) {
            if (actor->expression != NULL &&
                strcmp((*expressions)->items[i], actor->expression) == 0) {
                selected = (int)i;
            }
        }

        return selected;
    }

    if (place->actors == 2) {
        return actor->position == 2 ? 1 : 0;
    }

    if (actor->position < 0) {
        return 0;
    }

    return actor->position > 2 ? 2 : actor->position;
}

static void mano_script_actor_on_pick(int index, void *user) {
    const mano_script_actor_pick_t *pick = user;
    const mano_script_edit_speaker_field_t target = {pick->row, pick->field};

    mano_script_editor_host_apply_actor_change(mano_game_script_ui(pick->game),
                                               target, index);
}

static void
mano_script_actor_draw_field(const mano_game_t *game, const mano_frame_t *frame,
                             const mano_script_state_t *state, size_t row,
                             const mano_script_actor_field_place_t *place,
                             const mano_rect_t *inner, float field_y,
                             const mano_script_speaker_card_style_t *style) {
    const size_t field = place->field;
    const size_t actors = place->actors;

    const mano_rect_t field_box = {inner->x, field_y, inner->w,
                                   MANO_SCRIPT_ACTOR_CARD_FIELD_HEIGHT};

    const float field_label_width = style->field_label_widths[field];

    const mano_rect_t label_box = {
        field_box.x,
        field_box.y,
        field_label_width,
        field_box.h,
    };

    const size_t label_size = strlen(style->field_labels[field]);

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), label_box,
                                   style->field_labels[field], label_size,
                                   &style->field_label_style);

    const mano_rect_t box = {
        field_box.x + field_label_width + MANO_SCRIPT_ACTOR_LABEL_GAP,
        field_box.y,
        field_box.w - field_label_width - MANO_SCRIPT_ACTOR_LABEL_GAP,
        field_box.h,
    };

    const mano_script_line_t *line =
        mano_script_editor_host_selected_line(mano_game_script_ui(game));

    if (line == NULL || row >= line->actors.count) {
        return;
    }

    const mano_script_actor_t *actor = &line->actors.items[row];
    const mano_text_list_t *expressions = NULL;

    const int selected =
        mano_script_actor_field_selected(game, actor, place, &expressions);

    const mano_text_list_t *options = style->position_options;

    if (field == 0) {
        options = style->character_options;
    } else if (field == 1) {
        options = expressions;
    }

    const mano_script_dropdown_clip_t clip = {style->view, box};
    bool open = mano_script_state_actor_open(state, row, field);
    mano_script_edit_chrome_close_scrolled_dropdown(&clip, &open);
    const bool was = open;
    const bool position_field = field == 2;
    const mano_script_actor_pick_t pick = {game, row, field};

    const mano_script_dropdown_insets_t insets = {
        10.0F,
        26.0F,
        MANO_SCRIPT_EDIT_ARROW_MARGIN_TIGHT,
    };

    mano_script_edit_chrome_dropdown(
        frame,
        mano_widget_key_index("script-actor", sizeof("script-actor") - 1U,
                              (row * MANO_SCRIPT_EDIT_ACTOR_FIELDS) + field),
        box, options, selected, &open, style->alpha, mano_script_actor_on_pick,
        (void *)&pick, !position_field || actors > 1, true, insets, NULL);

    mano_script_state_set_actor_open(state, row, field, open);

    if (!was && open) {
        mano_script_edit_close_dropdowns(state, &open);
    }
}

static bool
mano_script_actor_draw_card(const mano_game_t *game, const mano_frame_t *frame,
                            const mano_script_state_t *state, size_t row,
                            size_t actors,
                            const mano_script_speaker_card_style_t *style,
                            const mano_rect_t *content, float y) {
    const mano_rect_t card = {content->x, y, content->w,
                              mano_script_actor_card_height()};

    const mano_card_geometry_t geometry = mano_card_geometry_flush(card, 10.0F);

    const mano_card_face_look_t face = {
        mano_theme_surface, true, mano_theme_border, MANO_TEXTURE_NONE, 0.0F,
        MANO_CARD_FIT_FILL, 0.0F, style->alpha,
    };

    mano_card_surface_draw_face(frame, &geometry, &face);

    const mano_rect_t inner = {
        card.x + MANO_SCRIPT_ACTOR_CARD_PADDING_X + MANO_THEME_STROKE,
        card.y + MANO_SCRIPT_ACTOR_CARD_PADDING_TOP + MANO_THEME_STROKE,
        card.w - (MANO_SCRIPT_ACTOR_CARD_PADDING_X + MANO_THEME_STROKE) * 2.0F,
        card.h -
            (MANO_SCRIPT_ACTOR_CARD_PADDING_TOP +
             MANO_SCRIPT_ACTOR_CARD_PADDING_BOTTOM + MANO_THEME_STROKE * 2.0F),
    };

    char title[96];
    const char *base = mano_script_tr("scriptSpeakerCharacter");

    const int written =
        snprintf(title, sizeof(title), "%s %zu", base, row + 1U);

    const size_t title_size = written > 0 ? (size_t)written : strlen(title);

    const mano_rect_t title_box = {
        inner.x,
        inner.y,
        inner.w,
        MANO_SCRIPT_ACTOR_CARD_HEADER_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), title_box, title,
                                   title_size, &style->title_style);

    const mano_rect_t remove_box = {
        mano_rect_right(inner) - style->remove_width,
        inner.y,
        style->remove_width,
        MANO_SCRIPT_ACTOR_CARD_HEADER_HEIGHT,
    };

    const mano_script_chrome_look_t look = {false, true, true,
                                            MANO_THEME_BODY_SIZE};

    if (mano_script_edit_chrome_button(
            frame,
            mano_widget_key_index("script-actor-remove",
                                  sizeof("script-actor-remove") - 1U, row),
            remove_box, style->remove_label, strlen(style->remove_label),
            style->alpha, look)) {
        mano_script_line_t *line =
            mano_script_editor_host_selected_line(mano_game_script_ui(game));

        if (line != NULL && row < line->actors.count) {
            free(line->actors.items[row].character_id);
            free(line->actors.items[row].expression);

            for (size_t i = row; i + 1U < line->actors.count; ++i) {
                line->actors.items[i] = line->actors.items[i + 1U];
            }

            --line->actors.count;
            memset(&line->actors.items[line->actors.count], 0,
                   sizeof(line->actors.items[line->actors.count]));

            if (line->actors.count == 1) {
                line->actors.items[0].position =
                    MANO_SCRIPT_ACTOR_LONE_POSITION;
            }

            for (size_t r = 0; r < MANO_SCRIPT_EDIT_ACTOR_ROWS; ++r) {
                for (size_t f = 0; f < MANO_SCRIPT_EDIT_ACTOR_FIELDS; ++f) {
                    mano_script_state_set_actor_open(state, r, f, false);
                }
            }

            mano_script_editor_host_save_script(mano_game_script_ui(game));
            return true;
        }
    }

    float field_y = inner.y + MANO_SCRIPT_ACTOR_CARD_HEADER_HEIGHT +
                    MANO_SCRIPT_ACTOR_CARD_HEADER_GAP;

    for (size_t field = 0; field < MANO_SCRIPT_EDIT_ACTOR_FIELDS; ++field) {
        const mano_script_actor_field_place_t place = {field, actors};

        mano_script_actor_draw_field(game, frame, state, row, &place, &inner,
                                     field_y, style);

        field_y += MANO_SCRIPT_ACTOR_CARD_FIELD_HEIGHT +
                   MANO_SCRIPT_ACTOR_CARD_FIELD_GAP;
    }

    return false;
}

void mano_script_actor_draw_speaker_cards(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_script_line_t *line,
    size_t actors, const mano_script_speaker_card_style_t *style,
    mano_rect_t content, float *y) {
    (void)line;

    for (size_t row = 0; row < actors; ++row) {
        if (mano_script_actor_draw_card(game, frame, state, row, actors, style,
                                        &content, *y)) {
            break;
        }

        *y += mano_script_edit_actor_card_band_height();
    }
}
