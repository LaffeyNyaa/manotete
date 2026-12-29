#include "manotete/game/ui/bots_conversation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/net/protocol_bot_types.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/driver_types.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_view_types.h"
#include "manotete/game/ui/screen.h"

static const char *text_or_empty(const char *text) {
    return text != NULL ? text : "";
}

static void destroy_rows(mano_bot_row_layout_list_t *rows) {
    for (size_t index = 0U; index < rows->count; ++index) {
        free(rows->items[index].name);
    }

    free(rows->items);
    rows->items = NULL;
    rows->count = 0U;
    rows->capacity = 0U;
}

static void row_styles_for(float opacity, mano_bots_row_styles_t *styles) {
    styles->reply = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    styles->reply.wrap = true;

    styles->heard = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    styles->heard.wrap = true;

    styles->notice = mano_make_text_style(
        (int)MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    styles->notice.wrap = true;

    styles->name = mano_make_text_style(
        (int)MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    styles->name.ellipsis = true;

    styles->system = mano_make_text_style(
        (int)MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    styles->system.wrap = true;
}

static bool row_system(mano_bot_entry_kind_t kind) {
    return kind == MANO_BOT_ENTRY_KIND_TOOLCALL ||
           kind == MANO_BOT_ENTRY_KIND_TOOLRESULT ||
           kind == MANO_BOT_ENTRY_KIND_OBSERVED;
}

static bool row_left(mano_bot_entry_kind_t kind) {
    return kind == MANO_BOT_ENTRY_KIND_REPLY;
}

static bool row_centered(mano_bot_entry_kind_t kind) {
    return kind == MANO_BOT_ENTRY_KIND_SITUATIONAL ||
           kind == MANO_BOT_ENTRY_KIND_NOTICE;
}

static const mano_text_style_t *
bubble_style(const mano_bot_row_layout_t *row,
             const mano_bots_row_styles_t *styles) {
    return row_left(row->kind)
               ? &styles->reply
               : (row_centered(row->kind) ? &styles->notice : &styles->heard);
}

static float appear_age(const mano_bot_window_view_t *view, uint32_t ordinal) {
    for (size_t index = 0U; index < view->appear.count; ++index) {
        if (view->appear.items[index].ordinal == ordinal) {
            return view->appear.items[index].age;
        }
    }

    return MANO_BOTS_CONVERSATION_APPEAR_SECONDS;
}

static char *duplicate_text(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy != NULL) {
        if (size > 0U) {
            memcpy(copy, text, size);
        }

        copy[size] = '\0';
    }

    return copy;
}

void mano_bots_conversation_draw_empty(mano_frame_t *frame, mano_rect_t pane,
                                       float opacity) {
    const mano_panel_look_t look = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), pane, look,
                                       opacity);

    const char *hint =
        mano_locale_tr(mano_locale_instance(), "botsConversationEmpty", 21);

    const mano_text_style_t style = mano_make_text_style(
        (int)MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_CENTER, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_rect_t box = {
        .x = pane.x,
        .y = mano_rect_center_y(pane) - (MANO_ROW_HEIGHT * 0.5F),
        .w = pane.w,
        .h = MANO_ROW_HEIGHT,
    };

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          hint, strlen(hint), box, &style);
}

static float draw_history_more(mano_frame_t *frame, const mano_bot_info_t *bot,
                               mano_bot_window_view_t *view,
                               mano_rect_t log_box, float top, bool ready,
                               float opacity, mano_play_room_driver_t *driver) {
    const char *more =
        mano_locale_tr(mano_locale_instance(), "botsViewMore", 12);

    const float button_width = MANO_SCREEN_HEADER_ACTION_MARGIN + 16.0F;

    if (bot->log_complete ||
        (view->entries.count == 0U && view->newest_requested)) {
        return top;
    }

    const mano_rect_t box = {
        .x = log_box.x,
        .y = top,
        .w = button_width,
        .h = MANO_ROW_HEIGHT,
    };

    const mano_button_style_t style = {
        .font_size = MANO_THEME_SMALL_SIZE,
        .alpha = opacity,
    };

    if (mano_button_widget_button(mano_frame_buttons(frame),
                                  mano_widget_key("play-bots-more", 14), box,
                                  more, strlen(more), &style) &&
        ready && driver != NULL) {
        view->pages += 1;

        const mano_play_bot_history_ref_t request = {
            .player_id = bot->player_id,
            .ordinal = view->entries.count == 0U
                           ? MANO_BOTS_CONVERSATION_NO_ORDINAL
                           : view->entries.items[0].ordinal,
        };

        mano_play_room_driver_request_bot_history(driver, &request);
    }

    return box.y + box.h + MANO_BOTS_CONVERSATION_LINE_GAP;
}

static void layout_row(mano_frame_t *frame, const mano_bot_view_entry_t *entry,
                       const char *bot_name,
                       const mano_bots_row_styles_t *styles, float area_width,
                       mano_bot_row_layout_t *row) {
    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    memset(row, 0, sizeof(*row));
    row->kind = entry->kind;
    row->ordinal = entry->ordinal;
    row->name = NULL;
    row->text = text_or_empty(entry->text);

    if (row_system(row->kind)) {
        row->width = area_width;

        row->text_height = mano_text_engine_measure_height(
            engine, row->text, strlen(row->text), &styles->system, area_width);

        row->height = row->text_height + MANO_BOTS_CONVERSATION_LINE_GAP;
        return;
    }

    const char *name_source =
        entry->speaker != NULL && entry->speaker[0] != '\0' ? entry->speaker
                                                            : bot_name;

    if (row_left(row->kind) && name_source != NULL && name_source[0] != '\0') {
        row->name = duplicate_text(name_source, strlen(name_source));
    }

    const mano_text_style_t *style = bubble_style(row, styles);

    const float max_width = (area_width * MANO_BOTS_CONVERSATION_BUBBLE_SHARE) -
                            (MANO_BOTS_CONVERSATION_BUBBLE_PADDING_X * 2.0F);

    const float single =
        mano_text_engine_measure(engine, row->text, strlen(row->text), style);

    row->width = single <= max_width ? single + 1.0F : max_width;

    row->text_height = mano_text_engine_measure_height(
        engine, row->text, strlen(row->text), style, row->width);

    row->height = row->text_height +
                  (MANO_BOTS_CONVERSATION_BUBBLE_PADDING_Y * 2.0F) +
                  MANO_BOTS_CONVERSATION_LINE_GAP;

    if (row->name != NULL) {
        row->name_height = mano_text_engine_measure_height(
            engine, row->name, strlen(row->name), &styles->name, area_width);

        row->height +=
            row->name_height + MANO_BOTS_CONVERSATION_BUBBLE_NAME_GAP;
    }
}

static void relayout_rows(mano_frame_t *frame, const mano_bot_info_t *bot,
                          mano_bot_window_view_t *view, size_t first,
                          size_t shown, float area_width,
                          const mano_bots_row_styles_t *styles) {
    destroy_rows(&view->rows);
    view->layout_valid = true;

    if (shown == 0U) {
        return;
    }

    view->rows.items = calloc(shown, sizeof(*view->rows.items));

    if (view->rows.items == NULL) {
        return;
    }

    view->rows.capacity = shown;
    view->rows.count = shown;

    for (size_t index = 0U; index < shown; ++index) {
        layout_row(frame, &view->entries.items[first + index],
                   bot->character_name, styles, area_width,
                   &view->rows.items[index]);
    }
}

static float advance_scroll(mano_bot_window_view_t *view, float viewport_height,
                            bool follow) {
    float content_height = 0.0F;

    for (size_t index = 0U; index < view->rows.count; ++index) {
        content_height += view->rows.items[index].height;
    }

    const float maximum = content_height > viewport_height
                              ? content_height - viewport_height
                              : 0.0F;

    view->scroll_target =
        view->scroll_target < 0.0F
            ? 0.0F
            : (view->scroll_target > maximum ? maximum : view->scroll_target);

    if (follow) {
        view->scroll_target = maximum;
    }

    if (view->maximum_seen <= 0.0F) {
        view->scroll_offset = view->scroll_target;
        view->scroll_velocity = 0.0F;
    } else {
        const mano_anim_spring_timing_t timing = {
            .delta_time = 0.016F,
            .omega = MANO_BOTS_CONVERSATION_SPRING_OMEGA,
        };

        view->scroll_offset =
            mano_anim_spring_step(view->scroll_offset, &view->scroll_velocity,
                                  view->scroll_target, timing);

        view->scroll_offset =
            view->scroll_offset < 0.0F
                ? 0.0F
                : (view->scroll_offset > maximum ? maximum
                                                 : view->scroll_offset);
    }

    if (view->entries.count > 0U) {
        view->newest_seen =
            view->entries.items[view->entries.count - 1U].ordinal;
    }

    view->maximum_seen = maximum;
    return maximum;
}

static void draw_row(mano_frame_t *frame, const mano_bot_row_layout_t *row,
                     const mano_bots_row_styles_t *styles, mano_rect_t area,
                     float opacity) {
    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    float y = area.y + row->appear_slide;
    const float tone = opacity * row->appear_alpha;

    if (row_system(row->kind)) {
        mano_text_style_t style = styles->system;
        style.tint = mano_color_scaled_alpha(style.tint, row->appear_alpha);

        mano_text_engine_draw(
            engine, draw, row->text, strlen(row->text),
            (mano_rect_t){
                .x = area.x, .y = y, .w = area.w, .h = row->text_height},
            &style);

        return;
    }

    const bool left = row_left(row->kind);

    if (row->name != NULL) {
        mano_text_style_t name_style = styles->name;

        name_style.tint =
            mano_color_scaled_alpha(name_style.tint, row->appear_alpha);

        mano_text_engine_draw(
            engine, draw, row->name, strlen(row->name),
            (mano_rect_t){
                .x = area.x, .y = y, .w = area.w, .h = row->name_height},
            &name_style);

        y += row->name_height + MANO_BOTS_CONVERSATION_BUBBLE_NAME_GAP;
    }

    const float bubble_width =
        row->width + (MANO_BOTS_CONVERSATION_BUBBLE_PADDING_X * 2.0F);

    const mano_rect_t bubble = {
        .x = left ? area.x : (area.x + area.w - bubble_width),
        .y = y,
        .w = bubble_width,
        .h =
            row->text_height + (MANO_BOTS_CONVERSATION_BUBBLE_PADDING_Y * 2.0F),
    };

    mano_draw_list_fill_rounded(
        draw, bubble,
        mano_color_scaled_alpha(left ? mano_theme_dialog : mano_theme_selected,
                                tone),
        radius);

    mano_draw_list_stroke(
        draw, bubble,
        mano_color_scaled_alpha(
            left ? mano_theme_border : mano_theme_border_strong, tone),
        radius, MANO_THEME_STROKE);

    const float text_x =
        left ? (bubble.x + MANO_BOTS_CONVERSATION_BUBBLE_PADDING_X)
             : (bubble.x + bubble.w - MANO_BOTS_CONVERSATION_BUBBLE_PADDING_X -
                row->width);

    mano_text_style_t style = *bubble_style(row, styles);
    style.tint = mano_color_scaled_alpha(style.tint, row->appear_alpha);

    mano_text_engine_draw(
        engine, draw, row->text, strlen(row->text),
        (mano_rect_t){.x = text_x,
                      .y = y + MANO_BOTS_CONVERSATION_BUBBLE_PADDING_Y,
                      .w = row->width,
                      .h = row->text_height},
        &style);
}

void mano_bots_conversation_draw(mano_frame_t *frame,
                                 const mano_bot_info_t *bot,
                                 mano_bot_window_view_t *view, mano_rect_t pane,
                                 bool ready, float opacity,
                                 mano_play_room_driver_t *driver) {
    const mano_panel_look_t look = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), pane, look,
                                       opacity);

    const mano_rect_t log_box = mano_rect_inset_uniform(pane, 12.0F);

    const float top = draw_history_more(frame, bot, view, log_box, log_box.y,
                                        ready, opacity, driver);

    const mano_rect_t lines_box = {
        .x = log_box.x,
        .y = top,
        .w = log_box.w,
        .h = log_box.y + log_box.h - top,
    };

    if (view == NULL || view->entries.count == 0U) {
        mano_bots_conversation_draw_empty(frame, pane, opacity);
        return;
    }

    const size_t loaded = MANO_BOTS_CONVERSATION_PAGE_SIZE +
                          (MANO_BOTS_CONVERSATION_PAGE_SIZE *
                           (view->pages > 0 ? (size_t)view->pages : 0U));

    const size_t shown =
        view->entries.count < loaded ? view->entries.count : loaded;

    const size_t first = view->entries.count - shown;

    const bool follow =
        view->entries.items[view->entries.count - 1U].ordinal !=
            view->newest_seen &&
        (view->maximum_seen <= 0.0F ||
         view->scroll_target + MANO_BOTS_CONVERSATION_BOTTOM_SLACK >=
             view->maximum_seen);

    mano_bots_row_styles_t styles;
    row_styles_for(opacity, &styles);
    relayout_rows(frame, bot, view, first, shown, lines_box.w, &styles);
    advance_scroll(view, lines_box.h, follow);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_push_clip(draw, lines_box);
    float ly = lines_box.y - view->scroll_offset;

    for (size_t index = 0U; index < view->rows.count; ++index) {
        mano_bot_row_layout_t *row = &view->rows.items[index];
        const float age = appear_age(view, row->ordinal);

        row->appear_alpha = age >= MANO_BOTS_CONVERSATION_APPEAR_SECONDS
                                ? 1.0F
                                : (age / MANO_BOTS_CONVERSATION_APPEAR_SECONDS);

        row->appear_slide = (1.0F - row->appear_alpha) * 8.0F;
        const float row_y = ly + row->appear_slide;

        if (row_y + row->height >= lines_box.y &&
            row_y <= lines_box.y + lines_box.h) {
            draw_row(frame, row, &styles,
                     (mano_rect_t){.x = lines_box.x,
                                   .y = row_y,
                                   .w = lines_box.w,
                                   .h = lines_box.h},
                     opacity);
        }

        ly += row->height;
    }

    mano_draw_list_pop_clip(draw);
}
