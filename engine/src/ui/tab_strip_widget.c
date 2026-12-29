#include "manotete/engine/ui/tab_strip_widget.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_tab_strip_widget {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
};

// Horizontal padding of one tab around its own label.
static const float PADDING_X = 12.0F;

// Thickness of the selection underline.
static const float INDICATOR_HEIGHT = 2.0F;

// How fast the underline chases the chosen label, and how close it has to get
// before it snaps instead of easing a remaining sliver forever.
static const float INDICATOR_RATE = 16.0F;

static const float INDICATOR_SNAP = 0.05F;

typedef struct tab_indicator_goal {
    float x;
    float w;
} tab_indicator_goal;

typedef struct tab_layout {
    float *text_widths;
    size_t count;
    float capacity;
} tab_layout;

typedef struct tab_sizing {
    bool fitted;
    float slice;
} tab_sizing;

static tab_layout allocate_text_widths(size_t count) {
    tab_layout layout = {NULL, 0, 0.0F};

    if (count == 0) {
        return layout;
    }

    layout.text_widths = malloc(count * sizeof(float));

    if (layout.text_widths == NULL) {
        return layout;
    }

    layout.count = count;
    layout.capacity = (float)count;

    return layout;
}

static tab_sizing measure_tabs(mano_tab_strip_widget_t *widget,
                               tab_layout *layout,
                               const mano_tab_label_t *labels, size_t count,
                               float gap, mano_rect_t row) {
    const float count_f = (float)count;

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    float wanted = gap * (count_f - 1.0F);

    for (size_t index = 0; index < count; ++index) {
        layout->text_widths[index] = mano_text_engine_measure(
            mano_surface_painter_text(widget->painter), labels[index].text,
            labels[index].size, &style);

        wanted += layout->text_widths[index] + (PADDING_X * 2.0F);
    }

    const float equal = (row.w - (gap * (count_f - 1.0F))) / count_f;

    tab_sizing sizing = {true, 0.0F};

    // A row that cannot hold the measured strip falls back to equal slices, so
    // a narrow window shrinks every tab rather than clipping the last one.
    sizing.fitted = wanted <= row.w || equal <= 0.0F;
    sizing.slice = sizing.fitted ? 0.0F : equal;

    return sizing;
}

static void chase_indicator(mano_tab_strip_widget_t *widget,
                            mano_widget_state_t *strip,
                            tab_indicator_goal goal) {
    if (!strip->indicator_known) {
        strip->indicator_x = goal.x;
        strip->indicator_w = goal.w;
        strip->indicator_known = true;

        return;
    }

    const float dt =
        mano_frame_metrics_dt(mano_frame_metrics_of(widget->frame));

    strip->indicator_x =
        mano_anim_ease(strip->indicator_x, (mano_anim_ease_motion_t){
                                               .target = goal.x,
                                               .delta_time = dt,
                                               .rate = INDICATOR_RATE,
                                           });

    if (fabsf(strip->indicator_x - goal.x) < INDICATOR_SNAP) {
        strip->indicator_x = goal.x;
    }

    strip->indicator_w =
        mano_anim_ease(strip->indicator_w, (mano_anim_ease_motion_t){
                                               .target = goal.w,
                                               .delta_time = dt,
                                               .rate = INDICATOR_RATE,
                                           });

    if (fabsf(strip->indicator_w - goal.w) < INDICATOR_SNAP) {
        strip->indicator_w = goal.w;
    }
}

static void draw_indicator(mano_tab_strip_widget_t *widget, mano_rect_t row,
                           const mano_widget_state_t *strip) {
    if (strip->indicator_w <= 0.0F) {
        return;
    }

    mano_draw_list_fill_rounded(
        mano_surface_painter_draw(widget->painter),
        (mano_rect_t){
            .x = strip->indicator_x,
            .y = mano_rect_bottom(row) - INDICATOR_HEIGHT,
            .w = strip->indicator_w,
            .h = INDICATOR_HEIGHT,
        },
        mano_theme_body_text, mano_uniform_corners(INDICATOR_HEIGHT * 0.5F));
}

static void paint_tab_label(mano_tab_strip_widget_t *widget, mano_rect_t box,
                            mano_tab_label_t label,
                            const mano_widget_state_t *state, float blend) {
    // The strip paints no face and no stroke, so selection owns the top step
    // and a press sinks whatever rung the label is on one down.
    const mano_text_steps_t steps = {
        .rest = mano_theme_secondary,
        .hover = mano_theme_body_text,
        .lit = mano_theme_body_text_hover,
    };

    const mano_state_shares_t shares = {
        .hover = state->hover,
        .select = blend,
        .press = state->press,
    };

    mano_surface_painter_label_centered(widget->painter, box, label.text,
                                        label.size, MANO_THEME_BODY_SIZE,
                                        mano_widget_text_color(steps, shares));
}

mano_tab_strip_widget_t *
mano_tab_strip_widget_create(mano_frame_t *frame,
                             mano_surface_painter_t *painter) {
    if (frame == NULL || painter == NULL) {
        return NULL;
    }

    mano_tab_strip_widget_t *widget = malloc(sizeof(*widget));

    if (widget == NULL) {
        return NULL;
    }

    widget->frame = frame;
    widget->painter = painter;

    return widget;
}

void mano_tab_strip_widget_destroy(mano_tab_strip_widget_t *widget) {
    free(widget);
}

int mano_tab_strip_widget_tabs(mano_tab_strip_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t row,
                               int selected, const mano_tab_label_t *labels,
                               size_t count, float gap) {
    if (labels == NULL || count == 0) {
        return -1;
    }

    tab_layout layout = allocate_text_widths(count);

    if (layout.text_widths == NULL) {
        return -1;
    }

    mano_widget_state_t *strip = mano_frame_state(widget->frame, id);

    const tab_sizing sizing =
        measure_tabs(widget, &layout, labels, count, gap, row);

    tab_indicator_goal goal = {row.x, 0.0F};

    float x = row.x;
    int picked = -1;

    for (size_t index = 0; index < count; ++index) {
        const float text_width = layout.text_widths[index];

        const mano_rect_t box = {
            .x = x,
            .y = row.y,
            .w = sizing.fitted ? text_width + (PADDING_X * 2.0F) : sizing.slice,
            .h = row.h,
        };

        const mano_widget_id_t item_id =
            (id * 31U) + (mano_widget_id_t)index + 1U;

        mano_widget_state_t *state = mano_frame_state(widget->frame, item_id);

        // A negative index can never equal `index`, so an unselected strip
        // keeps its underline goal at zero width.
        const bool chosen = selected >= 0 && (size_t)selected == index;

        const bool activated =
            mano_widget_pressable(widget->frame, item_id, box, state, true);

        const float blend = mano_widget_approach_select(
            widget->frame, state, chosen, MANO_HOVER_SPEED);

        if (chosen) {
            goal.x = box.x + ((box.w - text_width) * 0.5F);
            goal.w = text_width;
        }

        paint_tab_label(widget, box, labels[index], state, blend);

        if (activated && picked < 0) {
            picked = (int)index;
        }

        x = mano_rect_right(box) + gap;
    }

    chase_indicator(widget, strip, goal);
    draw_indicator(widget, row, strip);

    free(layout.text_widths);

    return picked;
}
