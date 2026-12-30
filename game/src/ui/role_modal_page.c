#include "manotete/game/ui/role_modal_page.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/ui_text.h"

#define DIALOG_PADDING 16.0F
#define DIALOG_CONTENT_TOP 52.0F
#define ROW_GAP 12.0F
#define WIDE_BUTTON_PADDING 14.0F

static void init_fade(mano_fade_t *fade, float speed) {
    fade->current = 0.0F;
    fade->target = 0.0F;
    fade->speed = speed;
}

void mano_role_modal_state_init(mano_role_modal_state_t *state) {
    memset(state, 0, sizeof(*state));
    init_fade(&state->role_list_modal, 8.0F);
    init_fade(&state->role_add_modal, 8.0F);
}

static bool listed_role(const mano_lobby_state_t *lobby, const char *id) {
    if (id == NULL) {
        return false;
    }

    for (size_t index = 0; index < lobby->prepared_roles.count; ++index) {
        const char *candidate = lobby->prepared_roles.items[index].character_id;

        if (candidate != NULL && strcmp(candidate, id) == 0) {
            return true;
        }
    }

    return false;
}

size_t mano_role_modal_page_candidates(const mano_lobby_state_t *lobby,
                                       const mano_character_t *characters,
                                       size_t character_count, size_t *out,
                                       size_t capacity) {
    size_t found = 0;

    for (size_t index = 0; index < character_count && found < capacity;
         ++index) {
        if (!listed_role(lobby, characters[index].id)) {
            out[found++] = index;
        }
    }

    return found;
}

void mano_role_modal_page_release_list_modal(mano_lobby_state_t *lobby,
                                             mano_role_modal_state_t *state) {
    if (state->role_list_cancelled) {
        mano_lobby_host_role_list_destroy(&lobby->prepared_roles);

        mano_lobby_host_role_list_copy(&lobby->prepared_roles,
                                       lobby->prepared_snapshot.items,
                                       lobby->prepared_snapshot.count);

        state->role_list_cancelled = false;
    }

    lobby->role_list_open = false;
    state->role_list_open = false;
    mano_fade_reset(&state->role_list_modal);
    mano_role_modal_page_release_add(state);
}

void mano_role_modal_page_begin_close_add(mano_role_modal_state_t *state) {
    state->role_add_dropdown_open = false;
    mano_fade_sync(&state->role_add_modal, false);
}

void mano_role_modal_page_release_add(mano_role_modal_state_t *state) {
    state->role_add_open = false;
    state->role_add_index = 0;
    state->role_add_dropdown_open = false;
    mano_fade_reset(&state->role_add_modal);
}

void mano_role_modal_page_open_add(mano_role_modal_state_t *state) {
    state->role_add_open = true;
    state->role_add_index = 0;
    state->role_add_dropdown_open = false;
    mano_fade_reset(&state->role_add_modal);
    mano_fade_sync(&state->role_add_modal, true);
}

void mano_role_modal_page_remove_role(mano_lobby_state_t *lobby, size_t index) {
    if (index >= lobby->prepared_roles.count) {
        return;
    }

    free(lobby->prepared_roles.items[index].character_id);

    memmove(&lobby->prepared_roles.items[index],
            &lobby->prepared_roles.items[index + 1],
            (lobby->prepared_roles.count - index - 1) *
                sizeof(*lobby->prepared_roles.items));

    --lobby->prepared_roles.count;
}

static const mano_character_t *
find_character(const mano_character_list_t *characters, const char *id) {
    if (characters == NULL || id == NULL) {
        return NULL;
    }

    for (size_t index = 0; index < characters->count; ++index) {
        if (characters->items[index].id != NULL &&
            strcmp(characters->items[index].id, id) == 0) {
            return &characters->items[index];
        }
    }

    return NULL;
}

bool mano_role_modal_page_draw_row(mano_frame_t *frame,
                                   mano_lobby_state_t *lobby,
                                   const mano_character_list_t *characters,
                                   const mano_role_row_layout_t *layout,
                                   size_t index) {
    if (index >= lobby->prepared_roles.count) {
        return false;
    }

    const float opacity = layout->opacity;

    const mano_rect_t band = {
        0.0F,
        layout->rows_top + MANO_ROLE_FIRST_GAP +
            (MANO_ROLE_ROW_PITCH * (float)index),
        layout->width,
        MANO_ROLE_ROW_HEIGHT,
    };

    const mano_widget_id_t band_id =
        mano_widget_key_index("role-row", 8, index);

    mano_widget_state_t *state = mano_frame_state(frame, band_id);

    mano_frame_approach(
        frame, &state->hover,
        (mano_anim_glide_t){mano_frame_hot(frame, band) ? 1.0F : 0.0F,
                            MANO_HOVER_SPEED});

    if (state->hover > 0.004F) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), band,
            mano_color_scaled_alpha(mano_theme_control_hover,
                                    opacity * state->hover));
    }

    const char *id = lobby->prepared_roles.items[index].character_id;
    const mano_character_t *character = find_character(characters, id);

    if (character != NULL) {
        const mano_color_t tint = {character->color[0], character->color[1],
                                   character->color[2], 255};

        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_SMALL_SIZE, mano_color_scaled_alpha(tint, opacity),
            MANO_TEXT_ALIGN_LEFT, MANO_ROLE_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        const mano_rect_t box = {0.0F, band.y, layout->name_width,
                                 MANO_ROLE_ROW_HEIGHT};

        mano_surface_painter_draw_text(
            mano_frame_surfaces(frame), box, character->name,
            character->name != NULL ? strlen(character->name) : 0, &style);
    }

    const float checkbox_size = 20.0F;

    const mano_rect_t unique_box = {
        layout->name_width + ((layout->name_width - checkbox_size) * 0.5F),
        band.y + ((MANO_ROLE_ROW_HEIGHT - checkbox_size) * 0.5F),
        checkbox_size,
        checkbox_size,
    };

    const bool unique = mano_button_widget_checkbox(
        mano_frame_buttons(frame),
        mano_widget_key_index("role-unique", 11, index), unique_box,
        lobby->prepared_roles.items[index].unique, true, opacity);

    if (unique != lobby->prepared_roles.items[index].unique) {
        lobby->prepared_roles.items[index].unique = unique;
    }

    const mano_button_style_t drop_style = {
        true,    false, false, MANO_THEME_SMALL_SIZE, MANO_TEXT_ALIGN_CENTER,
        opacity, 1.0F,
    };

    const mano_rect_t drop_box = {
        mano_rect_right(band) - MANO_ROLE_DROP_WIDTH,
        band.y + ((MANO_ROLE_ROW_HEIGHT - MANO_ROLE_DROP_HEIGHT) * 0.5F),
        MANO_ROLE_DROP_WIDTH,
        MANO_ROLE_DROP_HEIGHT,
    };

    return mano_button_widget_button(
        mano_frame_buttons(frame), mano_widget_key_index("role-drop", 9, index),
        drop_box, "\xC3\x97", 2, &drop_style);
}

void mano_role_modal_page_draw_header(mano_frame_t *frame,
                                      mano_lobby_state_t *lobby,
                                      mano_role_modal_state_t *state,
                                      const mano_character_list_t *characters,
                                      mano_rect_t content, float header_top,
                                      float name_width, float opacity) {
    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_ROLE_HEADER_HEIGHT, MANO_FONT_FACE_BODY);

    const char *character_label =
        mano_locale_tr(mano_locale_instance(), "roleListCharacter", 17);

    const char *unique_label =
        mano_locale_tr(mano_locale_instance(), "roleListUnique", 14);

    mano_surface_painter_draw_text(
        mano_frame_surfaces(frame),
        (mano_rect_t){content.x, header_top, name_width,
                      MANO_ROLE_HEADER_HEIGHT},
        character_label, character_label != NULL ? strlen(character_label) : 0,
        &style);

    mano_text_style_t center = style;
    center.align = MANO_TEXT_ALIGN_CENTER;

    mano_surface_painter_draw_text(
        mano_frame_surfaces(frame),
        (mano_rect_t){content.x + name_width, header_top, name_width,
                      MANO_ROLE_HEADER_HEIGHT},
        unique_label, unique_label != NULL ? strlen(unique_label) : 0, &center);

    const char *add_label =
        mano_locale_tr(mano_locale_instance(), "commonAdd", 9);

    const size_t add_size = add_label != NULL ? strlen(add_label) : 0;

    const mano_text_style_t add_text = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_body_text, MANO_TEXT_ALIGN_CENTER,
        MANO_ROLE_HEADER_HEIGHT, MANO_FONT_FACE_BODY);

    const float add_width =
        mano_text_engine_measure(
            mano_surface_painter_text(mano_frame_surfaces(frame)), add_label,
            add_size, &add_text) +
        ((WIDE_BUTTON_PADDING + MANO_THEME_STROKE) * 2.0F);

    size_t *candidates = characters != NULL
                             ? malloc(characters->count * sizeof(*candidates))
                             : NULL;

    const size_t candidate_count =
        candidates != NULL
            ? mano_role_modal_page_candidates(lobby, characters->items,
                                              characters->count, candidates,
                                              characters->count)
            : 0;

    free(candidates);

    const mano_button_style_t add_style = {
        false,
        false,
        candidate_count == 0,
        MANO_THEME_SMALL_SIZE,
        MANO_TEXT_ALIGN_CENTER,
        opacity,
        1.0F,
    };

    const mano_rect_t add_box = {
        mano_rect_right(content) - add_width,
        header_top,
        add_width,
        MANO_ROLE_HEADER_HEIGHT,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-add", sizeof("role-add") - 1U), add_box,
            add_label, add_size, &add_style)) {
        mano_role_modal_page_open_add(state);
    }
}

void mano_role_modal_page_draw_add_popup(
    mano_frame_t *frame, mano_lobby_state_t *lobby,
    mano_role_modal_state_t *state, const mano_character_list_t *characters,
    float opacity, bool ready) {
    if (characters == NULL || characters->count == 0) {
        return;
    }

    size_t *candidates = malloc(characters->count * sizeof(*candidates));

    if (candidates == NULL) {
        return;
    }

    const size_t candidate_count = mano_role_modal_page_candidates(
        lobby, characters->items, characters->count, candidates,
        characters->count);

    const float height = DIALOG_CONTENT_TOP + ROW_GAP + MANO_ROW_HEIGHT +
                         MANO_ROLE_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT +
                         DIALOG_PADDING + MANO_THEME_STROKE;

    const mano_panel_request_t request = {MANO_ROLE_ADD_WIDTH, height,
                                          MANO_SCREEN_PAGE_PADDING_Y};

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const mano_rect_t panel = mano_panel_box(viewport, request);
    const float alpha = mano_modal_alpha(opacity);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    mano_surface_painter_modal_backdrop(painter, alpha);

    const mano_panel_look_t look = {mano_theme_dialog, mano_theme_border_strong,
                                    MANO_THEME_PANEL_RADIUS};

    mano_surface_painter_panel_surface(painter, panel, look, alpha);

    const char *title =
        mano_locale_tr(mano_locale_instance(), "roleListAddTitle", 16);

    const mano_text_style_t title_style = mano_make_text_style(
        MANO_THEME_TITLE_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_TITLE);

    mano_surface_painter_draw_text(
        painter,
        (mano_rect_t){panel.x + DIALOG_PADDING, panel.y + 8.0F,
                      panel.w - (DIALOG_PADDING * 2.0F), 32.0F},
        title, title != NULL ? strlen(title) : 0, &title_style);

    const float inset = DIALOG_PADDING + MANO_THEME_STROKE;

    const mano_rect_t content = {
        panel.x + inset,
        panel.y + DIALOG_CONTENT_TOP,
        panel.w - (inset * 2.0F),
        panel.h - DIALOG_CONTENT_TOP - inset,
    };

    const float label_width = (content.w - ROW_GAP) * 0.40F;
    const float control_x = content.x + label_width + ROW_GAP;
    const float control_w = content.w - label_width - ROW_GAP;
    const float row_top = content.y + ROW_GAP;

    const char *label =
        mano_locale_tr(mano_locale_instance(), "roleListCharacter", 17);

    mano_screen_field_label(
        frame, (mano_rect_t){content.x, row_top, label_width, MANO_ROW_HEIGHT},
        label, label != NULL ? strlen(label) : 0, opacity, 0.0F);

    const size_t option_count = candidate_count + 1;
    mano_dropdown_option_t *options = calloc(option_count, sizeof(*options));

    if (options != NULL) {
        const char *pick =
            mano_locale_tr(mano_locale_instance(), "roleListPick", 12);

        options[0].text = pick;
        options[0].size = pick != NULL ? strlen(pick) : 0;

        for (size_t index = 0; index < candidate_count; ++index) {
            const char *name = characters->items[candidates[index]].name;
            options[index + 1].text = name;
            options[index + 1].size = name != NULL ? strlen(name) : 0;
        }

        const size_t shown =
            state->role_add_index > 0 &&
                    (size_t)state->role_add_index < option_count
                ? (size_t)state->role_add_index
                : 0;

        const mano_rect_t value_box = {control_x, row_top, control_w,
                                       MANO_ROW_HEIGHT};

        const bool value_pressed = mano_dropdown_widget_button(
            mano_frame_dropdowns(frame),
            mano_widget_key("role-add-choice", sizeof("role-add-choice") - 1U),
            value_box, options[shown].text, options[shown].size,
            &state->role_add_dropdown_open, true, opacity);

        if (value_pressed) {
            if (state->role_add_index < 0 ||
                (size_t)state->role_add_index >= option_count) {
                state->role_add_index = 0;
            }
        }

        const int picked = mano_dropdown_widget_panel_pick(
            mano_frame_dropdowns(frame),
            mano_widget_key("role-add-choice", sizeof("role-add-choice") - 1U),
            value_box, option_count);

        if (picked >= 0 && (size_t)picked < option_count) {
            state->role_add_index = picked;
            state->role_add_dropdown_open = false;
        }

        if (state->role_add_dropdown_open) {
            mano_dropdown_widget_panel(
                mano_frame_dropdowns(frame),
                mano_widget_key("role-add-choice",
                                sizeof("role-add-choice") - 1U),
                value_box, options, option_count, 1.0F, opacity, true,
                (size_t)(state->role_add_index > 0 ? state->role_add_index : 0),
                false);
        }

        free(options);
    }

    const mano_rect_t footer = {
        content.x,
        mano_rect_bottom(content) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        content.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const float gap = 12.0F;
    const float button_width = (footer.w - gap) * 0.5F;

    const mano_rect_t confirm_box = {footer.x, footer.y, button_width,
                                     footer.h};

    const mano_rect_t cancel_box = {footer.x + button_width + gap, footer.y,
                                    button_width, footer.h};

    const char *confirm_label =
        mano_locale_tr(mano_locale_instance(), "commonAdd", 9);

    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_button_style_t confirm_style = {
        false,   false, state->role_add_index <= 0, 0, MANO_TEXT_ALIGN_CENTER,
        opacity, 1.0F,
    };

    const mano_button_style_t cancel_style = {
        false, false, false, 0, MANO_TEXT_ALIGN_CENTER, opacity, 1.0F,
    };

    const bool confirmed =
        ready &&
        mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-add-confirm",
                            sizeof("role-add-confirm") - 1U),
            confirm_box, confirm_label,
            confirm_label != NULL ? strlen(confirm_label) : 0, &confirm_style);

    const bool canceled =
        ready &&
        mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-add-cancel", sizeof("role-add-cancel") - 1U),
            cancel_box, cancel_label,
            cancel_label != NULL ? strlen(cancel_label) : 0, &cancel_style);

    if (confirmed && state->role_add_index > 0 &&
        (size_t)state->role_add_index <= candidate_count) {
        const size_t picked = candidates[(size_t)state->role_add_index - 1];
        const mano_character_t *choice = &characters->items[picked];
        const size_t index = lobby->prepared_roles.count;

        if (mano_lobby_host_role_list_copy(&lobby->prepared_roles,
                                           lobby->prepared_roles.items,
                                           lobby->prepared_roles.count + 1)) {
            const size_t length = choice->id != NULL ? strlen(choice->id) : 0;

            lobby->prepared_roles.items[index].character_id =
                mano_ui_text_duplicate(choice->id, length);

            if (lobby->prepared_roles.items[index].character_id != NULL) {
                lobby->prepared_roles.items[index].unique = false;
            }

            mano_role_modal_page_begin_close_add(state);
        }
    } else if (canceled) {
        mano_role_modal_page_begin_close_add(state);
    }

    free(candidates);
}
