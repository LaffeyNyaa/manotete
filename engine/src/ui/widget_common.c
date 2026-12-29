#include "manotete/engine/ui/widget_common.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/color.h"

// Panel sizing floors, so an unusually narrow or short viewport can never
// collapse a floating panel to a sliver.
static const float PANEL_MINIMUM_WIDTH = 240.0F;

static const float PANEL_MINIMUM_HEIGHT = 120.0F;

static const float DROPDOWN_ITEM_HEIGHT = 38.0F;

// Below needs room for this many rows before it is worth keeping the panel
// pointed down; fewer than that and more room above flips it up.
static const float DROPDOWN_FLIP_MINIMUM_ROWS = 3.0F;

void mano_widget_state_init(mano_widget_state_t *state) {
    if (state != NULL) {
        memset(state, 0, sizeof(*state));
    }
}

void mano_widget_state_release(mano_widget_state_t *state) {
    if (state == NULL) {
        return;
    }

    for (size_t index = 0U; index < state->undo.count; ++index) {
        free(state->undo.items[index].text);
    }

    for (size_t index = 0U; index < state->redo.count; ++index) {
        free(state->redo.items[index].text);
    }

    free(state->history_text);
    free(state->mask);
    free(state->undo.items);
    free(state->redo.items);
    free(state->row_spans.items);

    memset(state, 0, sizeof(*state));
}

float mano_modal_alpha(float opacity) {
    if (opacity < 0.0F) {
        return 0.0F;
    }

    if (opacity > 1.0F) {
        return 1.0F;
    }

    return opacity;
}

static mano_color_t ladder_step(mano_text_steps_t steps, float reached) {
    if (reached <= 1.0F) {
        return mano_color_mix(steps.rest, steps.hover, reached);
    }

    return mano_color_mix(steps.hover, steps.lit, reached - 1.0F);
}

mano_color_t mano_widget_text_color(mano_text_steps_t steps,
                                    mano_state_shares_t shares) {
    const float hovered = mano_modal_alpha(shares.hover);
    const float selected = mano_modal_alpha(shares.select);
    const float held = mano_modal_alpha(shares.press);

    // Selection owns the top step rather than adding to hover, so a hovered
    // and selected label stays on the lit rung instead of climbing past it.
    const float from_hover =
        hovered > selected * 2.0F ? hovered : selected * 2.0F;

    const float sunk = from_hover - 1.0F > 0.0F ? from_hover - 1.0F : 0.0F;

    return mano_color_mix(ladder_step(steps, from_hover),
                          ladder_step(steps, sunk), held);
}

mano_color_t mano_widget_face_color(mano_face_steps_t steps,
                                    mano_state_shares_t shares) {
    const float hovered = mano_modal_alpha(shares.hover);
    const float selected = mano_modal_alpha(shares.select);
    const float held = mano_modal_alpha(shares.press);

    const mano_color_t hovered_face =
        mano_color_mix(steps.rest, steps.hover, hovered);

    const mano_color_t raised =
        mano_color_mix(hovered_face, steps.lit, selected);

    // The pressed step lands last, so a press still reads on a control that is
    // already hovered or selected.
    return mano_color_mix(raised, steps.press, held);
}

mano_color_t mano_widget_with_state(mano_color_t base, mano_color_t hover,
                                    mano_color_t press, float hover_amount,
                                    float press_amount) {
    const mano_face_steps_t steps = {
        .rest = base,
        .hover = hover,
        .lit = base,
        .press = press,
    };

    const mano_state_shares_t shares = {
        .hover = hover_amount,
        .select = 0.0F,
        .press = press_amount,
    };

    return mano_widget_face_color(steps, shares);
}

mano_rect_t mano_text_content_box(mano_rect_t box) {
    const mano_edge_insets_t padding = {
        MANO_TEXT_BOX_PADDING_X,
        MANO_TEXT_BOX_PADDING_Y,
        MANO_TEXT_BOX_PADDING_X,
        MANO_TEXT_BOX_PADDING_Y,
    };

    return mano_rect_inset(box, padding);
}

mano_text_selection_t mano_selection_span(size_t caret, size_t anchor) {
    const mano_text_selection_t span = {
        .begin = caret < anchor ? caret : anchor,
        .end = caret > anchor ? caret : anchor,
    };

    return span;
}

mano_text_result_t mano_strip_carriage_returns(const char *text, size_t size) {
    mano_text_result_t result = {
        .status = MANO_OK,
        .text = NULL,
    };

    if (text == NULL && size > 0U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    char *stripped = malloc(size + 1U);

    if (stripped == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    size_t written = 0;

    for (size_t index = 0; index < size; ++index) {
        if (text[index] != '\r') {
            stripped[written++] = text[index];
        }
    }

    stripped[written] = '\0';

    result.text = stripped;
    return result;
}

mano_edit_command_t mano_edit_command_of(mano_key_event_t key) {
    if ((key.modifiers & SDL_KMOD_CTRL) == 0U) {
        return MANO_EDIT_COMMAND_NONE;
    }

    switch (key.keycode) {
    case SDLK_A:
        return MANO_EDIT_COMMAND_SELECT_ALL;
    case SDLK_C:
        return MANO_EDIT_COMMAND_COPY;
    case SDLK_X:
        return MANO_EDIT_COMMAND_CUT;
    case SDLK_V:
        return MANO_EDIT_COMMAND_PASTE;
    case SDLK_Z:
        return MANO_EDIT_COMMAND_UNDO;
    case SDLK_Y:
        return MANO_EDIT_COMMAND_REDO;
    default:
        return MANO_EDIT_COMMAND_NONE;
    }
}

static float at_least_zero(float value) { return value > 0.0F ? value : 0.0F; }

static float larger(float first, float second) {
    return first > second ? first : second;
}

static float smaller(float first, float second) {
    return first < second ? first : second;
}

mano_rect_t mano_panel_box(mano_rect_t viewport, mano_panel_request_t request) {
    const float margin = at_least_zero(request.margin);
    const float room_w = at_least_zero(viewport.w - (margin * 2.0F));
    const float room_h = at_least_zero(viewport.h - (margin * 2.0F));

    // A panel asks for a size; zero fills the room the margin leaves. Either
    // way it stays inside that room but keeps a floor, so an unusually narrow
    // or short viewport can never collapse it to a sliver.
    const float floor_w = smaller(PANEL_MINIMUM_WIDTH, room_w);
    const float floor_h = smaller(PANEL_MINIMUM_HEIGHT, room_h);

    const float wanted_w =
        request.width > 0.0F ? smaller(request.width, room_w) : room_w;

    const float wanted_h =
        request.height > 0.0F ? smaller(request.height, room_h) : room_h;

    const float width = larger(wanted_w, floor_w);
    const float height = larger(wanted_h, floor_h);

    const mano_rect_t result = {
        margin + ((room_w - width) * 0.5F),
        margin + ((room_h - height) * 0.5F),
        width,
        height,
    };

    return result;
}

mano_rect_t mano_dropdown_panel_rect(mano_rect_t viewport, float shown,
                                     mano_rect_t value_box,
                                     size_t option_count) {
    const float wanted =
        smaller(320.0F, ((float)option_count * DROPDOWN_ITEM_HEIGHT) + 2.0F);

    const float slide = (1.0F - shown) * 6.0F;

    const float below_top = value_box.y + 40.0F + slide;
    const float below_room = at_least_zero(viewport.h - below_top - 8.0F);
    const float above_room = at_least_zero(value_box.y - 8.0F);

    // A button near the bottom of a short screen has barely any room below, so
    // the panel opens upward with its bottom resting on the button top, capped
    // to whatever space that side really has. It only flips when below cannot
    // show a few rows and above shows strictly more.
    if (below_room < smaller(wanted, DROPDOWN_ITEM_HEIGHT *
                                         DROPDOWN_FLIP_MINIMUM_ROWS) &&
        above_room > below_room) {
        const float height = smaller(wanted, above_room);

        const mano_rect_t flipped = {
            value_box.x,
            value_box.y - height - 2.0F + slide,
            value_box.w,
            height,
        };

        return flipped;
    }

    const mano_rect_t below = {
        value_box.x,
        below_top,
        value_box.w,
        smaller(wanted, below_room),
    };

    return below;
}

mano_rect_t mano_dropdown_panel_box(mano_rect_t viewport, mano_rect_t value_box,
                                    size_t option_count, float reveal) {
    return mano_dropdown_panel_rect(viewport, mano_modal_alpha(reveal),
                                    value_box, option_count);
}
