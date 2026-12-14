#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

bool dropdown_button(frame_state &frame, widget_id id, const rect &box,
                     std::string_view label, bool &open, bool enabled,
                     float opacity) {
    widget_state &state = frame.state(id);
    const bool activated = pressable(frame, id, box, state, enabled);
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    if (activated) {
        open = !open;
    }

    const corners radius = uniform_corners(theme::control_radius);

    const float on = std::clamp(state.enabled, 0.0f, 1.0f);

    color face = with_state(theme::control, theme::control_hover,
                            theme::control_press, state.hover, state.press);

    color line = with_state(theme::border, theme::border_hover,
                            theme::border_press, state.hover, state.press);

    color text = mix(theme::body_text, theme::body_text_hover, state.hover);

    if (open) {
        face = theme::control_hover;
        line = theme::border_strong;
    }

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);
    text = mix(theme::disabled_text, text, on);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);
    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    label_centered(frame, box.inset(theme::stroke, 0.0f, theme::stroke, 0.0f),
                   label, 18, text.scaled_alpha(alpha));

    text_style arrow = make_text_style(
        18, mix(theme::disabled_text, theme::secondary, on).scaled_alpha(alpha),
        text_align::Center);

    arrow.line_height = box.h;

    frame.text->draw(
        *frame.draw, "\xE2\x96\xBC",
        {.x = box.right() - 40.0f, .y = box.y, .w = 30.0f, .h = box.h}, arrow);

    return activated;
}

namespace {
constexpr float dropdown_item_height = 38.0f;
constexpr float dropdown_radius = 8.0f;

/** The wheel and the pan scroll every scrollable panel to its target with the
    same glide, so the dropdown and a generic scroll area never feel different.
 */
constexpr float scroll_rate = 22.0f;

constexpr float scroll_snap = 0.05f;

/** Rows a panel must still show below before flipping above the button is worth
    the change of side, so a panel that comfortably fits downward never jumps.
 */
constexpr float dropdown_flip_minimum_rows = 3.0f;

rect dropdown_panel_rect(const frame_state &frame, float shown,
                         const rect &value_box, std::size_t option_count) {
    const auto dp_height = static_cast<float>(frame.dp_height);

    const float desired = std::min(
        320.0f,
        (static_cast<float>(option_count) * dropdown_item_height) + 2.0f);

    const float slide = (1.0f - shown) * 6.0f;

    // The panel is anchored to the safe area rather than to the window, so a
    // phone's navigation bar never covers its last option.
    const float below_top = value_box.y + 40.0f + slide;

    const float below_room = std::max(0.0f, dp_height - below_top - 8.0f);

    const float above_room = std::max(0.0f, value_box.y - 8.0f);

    // A button near the bottom of a short screen has barely any room below, so
    // the panel opens upward with its bottom resting on the button top, capped
    // to whatever space that side really has. It only flips when below cannot
    // show a few rows and above shows strictly more.
    if (below_room < std::min(desired, dropdown_item_height *
                                           dropdown_flip_minimum_rows) &&
        above_room > below_room) {
        const float height = std::min(desired, above_room);

        return {
            .x = value_box.x,
            .y = value_box.y - height - 2.0f + slide,
            .w = value_box.w,
            .h = height,
        };
    }

    return {
        .x = value_box.x,
        .y = below_top,
        .w = value_box.w,
        .h = std::min(desired, below_room),
    };
}

struct visible_rows {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/** How far a list is scrolled and how much of it shows; one value so a scroll
    offset never shares an argument group with the option count. */
struct scroll_window {
    float offset = 0.0f;
    float height = 0.0f;
};

/** The half-open row range a panel of `height` shows at `offset`, so a long
    list only paints what the clip can show. */
visible_rows visible_row_range(std::size_t option_count,
                               const scroll_window &window) {
    visible_rows range;

    const auto first =
        static_cast<std::size_t>(window.offset / dropdown_item_height);

    range.begin = std::min(option_count, first);

    const auto end = static_cast<std::size_t>(
        std::ceil((window.offset + window.height) / dropdown_item_height));

    range.end = std::min(option_count, end);

    return range;
}

/** Who may take the wheel and the pan for a scrollable surface: a dropdown
    panel paints above the screen, so only the pointer inside its own box
    scrolls it, while a region also refuses the wheel an open popup or a focused
    text area above it already owns.
 */
enum class scroll_scope : std::uint8_t { Region, Popup };

/** Takes a press that lands in the scrollbar's hit band: on the thumb it grabs
    and remembers the grip, so the drag continues from exactly where the pointer
    caught the bar; on the bare track it pages one viewport instead, because a
    pointer aiming at the thin painted bar misses it by a few dp routinely, and
    centering a long thumb on a near miss throws the view as badly as the old
    thumb-press jump did. */
void scrollbar_press(frame_state &frame, widget_id id, widget_state &state,
                     const scroll_metrics &metrics, const rect &hit,
                     bool &follow_pointer) {
    if (!frame.interactive || frame.blocked || !frame.mouse_pressed ||
        frame.pressed_id != 0 || !hit.contains(frame.mouse)) {
        return;
    }

    const float bar_top = scroll_metrics_bar_y(metrics, state.scroll_shown);

    const bool on_thumb = frame.mouse.y >= bar_top &&
                          frame.mouse.y < bar_top + metrics.bar_height;

    frame.pressed_id = id;

    if (on_thumb) {
        state.dragging = true;
        state.scroll_grab = frame.mouse.y - bar_top;
        follow_pointer = true;
    } else {
        const bool above = frame.mouse.y < bar_top;
        state.scroll += above ? -metrics.view.h : metrics.view.h;
    }
}

/** Advances one scrollable surface and returns the offset it paints: takes the
    wheel, the pan and the scrollbar drag, clamps the target and eases the shown
    offset toward it, so a dropdown panel and a scroll region glide and drag
    alike. A press on the thumb follows the finger from where it was caught,
    and a press beside it pages the view, so neither ever snaps the bar under
    the pointer; see scrollbar_press. A grabbed thumb then follows the pointer
    for as long as it is held and lets go only when the pointer
    comes up: a touch drag suppresses the click of its own release and outlives
    a long press while the finger stays down, so ending the drag on either
    signal would cut a scroll the instant a finger rested or drifted. While a
    thumb is held the surface refuses the touch pan the same finger produces, so
    one drag never scrolls the page twice, and it claims the finger so no other
    surface under it takes the pan either. A panel with nothing to scroll still
    swallows the wheel because it covers the surface behind it, while a region
    with nothing to scroll leaves the wheel to the controls inside it. */
float update_scroll(frame_state &frame, widget_id id, widget_state &state,
                    const rect &area, const scroll_metrics &metrics,
                    scroll_scope scope) {
    const float maximum = metrics.maximum;

    if (maximum <= 0.0f) {
        if (scope == scroll_scope::Popup && frame.interactive &&
            !frame.blocked && area.contains(frame.mouse) &&
            frame.wheel != 0.0f) {
            frame.wheel_used = true;
        }

        state.scroll = 0.0f;
        state.scroll_shown = 0.0f;
        return 0.0f;
    }

    bool owns_input = false;

    // A popup still obeys the frame's input gates, so a dropdown under a screen
    // fade or behind a modal takes no wheel and no pan while it is meant to be
    // quiet; `hot` already carries both gates for a region.
    if (scope == scroll_scope::Popup) {
        owns_input =
            frame.interactive && !frame.blocked && area.contains(frame.mouse);
    } else {
        owns_input = frame.hot(area) &&
                     !frame.popup_wheel_area.contains(frame.mouse) &&
                     !frame.text_scroll_area.contains(frame.mouse);
    }

    if (state.dragging && !pointer_held(frame)) {
        state.dragging = false;
    }

    bool follow_pointer = false;

    if (owns_input && frame.wheel != 0.0f && !frame.wheel_used) {
        state.scroll -= frame.wheel * wheel_step;
        frame.wheel_used = true;
    }

    if (owns_input && frame.touch.panning && !state.dragging &&
        !finger_taken(frame, id)) {
        state.scroll -= frame.touch.pan_delta.y;
        follow_pointer = true;

        // A region that actually moved claims the finger for the rest of the
        // drag, so a second surface under the same touch yields to it and one
        // finger drives one surface. The grab stays off a popup so the panel on
        // top keeps its own pan once a region has yielded through the stale
        // `popup_wheel_area`; nothing here disturbs a thumb that already holds.
        if (scope == scroll_scope::Region) {
            frame.touch_capture = id;
        }
    }

    const rect hit = scrollbar_hit_rect(metrics, frame.touch.finger_down);

    scrollbar_press(frame, id, state, metrics, hit, follow_pointer);

    if (state.dragging) {
        frame.touch_capture = id;
    }

    if (state.dragging && metrics.range > 0.0f) {
        state.scroll = scroll_metrics_drag_target(
            metrics, frame.mouse.y - state.scroll_grab);

        follow_pointer = true;
    }

    state.scroll = std::clamp(state.scroll, 0.0f, maximum);

    state.scroll_shown = std::clamp(state.scroll_shown, 0.0f, maximum);

    if (follow_pointer ||
        std::fabs(state.scroll_shown - state.scroll) < scroll_snap) {
        state.scroll_shown = state.scroll;
    } else {
        state.scroll_shown = engine::core::ease(
            state.scroll_shown, state.scroll, frame.dt, scroll_rate);
    }

    return state.scroll_shown;
}
} // namespace

rect dropdown_panel_box(const frame_state &frame, const rect &value_box,
                        std::size_t option_count, float reveal) {
    return dropdown_panel_rect(frame, std::clamp(reveal, 0.0f, 1.0f), value_box,
                               option_count);
}

void dropdown_panel(frame_state &frame, widget_id id, const rect &value_box,
                    const std::vector<std::string> &options, float reveal,
                    float opacity) {
    const float shown = std::clamp(reveal, 0.0f, 1.0f);
    const float tone = std::clamp(opacity, 0.0f, 1.0f);
    const float alpha = shown * tone;

    const rect panel =
        dropdown_panel_rect(frame, shown, value_box, options.size());

    const rect inner = panel.inset(theme::stroke);

    const float content =
        static_cast<float>(options.size()) * dropdown_item_height;

    const scroll_metrics metrics = scroll_metrics_for(inner, content);
    const float maximum = metrics.maximum;

    widget_state &state = frame.state(id);

    const float offset =
        update_scroll(frame, id, state, panel, metrics, scroll_scope::Popup);

    frame.popup_wheel_area = panel;

    const corners radius = uniform_corners(dropdown_radius);

    const auto fade = [alpha](const color &value) {
        return value.scaled_alpha(alpha);
    };

    frame.draw->fill_rounded(panel, fade(theme::dialog), radius);

    frame.draw->stroke(panel, fade(theme::border_strong), radius,
                       theme::stroke);

    frame.draw->push_clip(inner);

    const float row_width = scroll_content_width(inner, content);

    const visible_rows rows = visible_row_range(
        options.size(), {.offset = offset, .height = inner.h});

    for (std::size_t index = rows.begin; index < rows.end; ++index) {
        const rect row{
            .x = inner.x,
            .y = inner.y - offset +
                 (static_cast<float>(index) * dropdown_item_height),
            .w = row_width,
            .h = dropdown_item_height,
        };

        const rect visible_row = row.intersect(inner);
        const bool hot = !frame.blocked && visible_row.contains(frame.mouse);

        const widget_id item_id =
            (id * 31u) + static_cast<widget_id>(index) + 1u;

        widget_state &item_state = frame.state(item_id);

        const bool held =
            hot && frame.mouse_down && frame.pressed_id == item_id;

        frame.approach(item_state.press, {
                                             .target = held ? 1.0f : 0.0f,
                                             .speed = card_press_speed,
                                         });

        if (hot || item_state.press > 0.0f) {
            const float corner = dropdown_radius - theme::stroke;

            const corners highlight_radius{
                .top_left = index == rows.begin ? corner : 0.0f,
                .top_right = index == rows.begin ? corner : 0.0f,
                .bottom_right = index + 1 == rows.end ? corner : 0.0f,
                .bottom_left = index + 1 == rows.end ? corner : 0.0f,
            };

            const color highlight = mix(theme::control_hover,
                                        theme::control_press, item_state.press);

            frame.draw->fill_rounded(visible_row, fade(highlight),
                                     highlight_radius);
        }

        label_centered(frame, row.inset(12.0f, 0.0f, 12.0f, 0.0f),
                       options.at(index), 18,
                       fade(hot ? theme::body_text_hover : theme::body_text));
    }

    // The panel is not a scroll_area, so it pops the clip it pushed here and
    // paints its bar through the shared geometry, leaving the frame's scroll
    // depth untouched.
    frame.draw->pop_clip();

    if (maximum > 0.0f) {
        const bool bar_hot =
            frame.interactive && !frame.blocked &&
            scrollbar_hit_rect(metrics, frame.touch.finger_down)
                .contains(frame.mouse);

        paint_scrollbar(*frame.draw, metrics,
                        {
                            .offset = offset,
                            .alpha = alpha,
                            .hot = bar_hot,
                            .dragging = state.dragging,
                        });
    }
}

int dropdown_panel_pick(frame_state &frame, widget_id id, const rect &value_box,
                        std::size_t option_count) {
    if (frame.blocked) {
        return -1;
    }

    const rect panel =
        dropdown_panel_rect(frame, 1.0f, value_box, option_count);

    // The panel claims the wheel here, in the screen pass, so a region drawn
    // after this pick yields in the same frame; `dropdown_panel` republishes it
    // from the popup for the enclosing region that drew before it. A faded or
    // modally covered panel claims nothing.
    if (frame.interactive) {
        frame.popup_wheel_area = panel;
    }

    const rect inner = panel.inset(theme::stroke);

    const float content =
        static_cast<float>(option_count) * dropdown_item_height;

    const float maximum = std::max(0.0f, content - inner.h);

    const float scroll =
        std::clamp(frame.state(id).scroll_shown, 0.0f, maximum);

    const float row_width = scroll_content_width(inner, content);

    int picked = -1;

    for (std::size_t index = 0; index < option_count; ++index) {
        const rect item{
            .x = inner.x,
            .y = inner.y - scroll +
                 (static_cast<float>(index) * dropdown_item_height),
            .w = row_width,
            .h = dropdown_item_height,
        };

        if (item.bottom() <= inner.y || item.y >= inner.bottom()) {
            continue;
        }

        const widget_id item_id =
            (id * 31u) + static_cast<widget_id>(index) + 1u;

        // The row already stops short of the scrollbar gutter, so a press in
        // the bar's band is never taken as a pick of the option behind it.
        const bool hot =
            inner.contains(frame.mouse) && item.contains(frame.mouse);

        if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
            frame.pressed_id = item_id;
        }

        if (frame.mouse_released && frame.pressed_id == item_id) {
            frame.pressed_id = 0;

            if (hot) {
                picked = static_cast<int>(index);
            }
        }
    }

    return picked;
}

void progress_bar(frame_state &frame, const rect &box, float fraction) {
    progress_bar_style style;
    style.radius = uniform_corners(box.h * 0.5f);
    style.track = theme::input;
    style.border = theme::border;
    style.fill_top = theme::accent_gradient_top;
    style.fill_bottom = theme::accent_gradient_bottom;
    style.text = theme::body_text;
    style.label_inset = theme::stroke;
    style.fill_floor = style.radius.top_left;

    draw_progress_bar(*frame.draw, *frame.text, box, fraction, style);
}

namespace {
/** What the pointer phase of a card decided, so the paint phase can react
    without re-deriving the press, hover and delete-cross state. */
struct card_feedback {
    bool over_delete = false;
    rect delete_box{};
};

card_feedback update_card_interaction(frame_state &frame, widget_state &state,
                                      widget_id id, const rect &box,
                                      const card_style &style,
                                      card_result &result) {
    const float opacity = std::clamp(style.opacity, 0.0f, 1.0f);
    const bool enabled = !style.disabled;
    const bool interactive = enabled && opacity >= 1.0f;

    const rect delete_box = {
        .x = box.right() - delete_margin - delete_size,
        .y = box.y + delete_margin,
        .w = delete_size,
        .h = delete_size,
    };

    bool over_delete = false;

    if (style.deletable && interactive && frame.hot(delete_box) &&
        frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        state.dragging = true;
        over_delete = true;
    }

    // The press decides which action the release completes, so dragging from
    // the body onto the cross must not delete and the other way must not open.
    if (frame.pressed_id == id && frame.mouse_down && style.deletable &&
        state.dragging && interactive && frame.hot(delete_box)) {
        over_delete = true;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;

        const bool delete_armed = state.dragging;
        state.dragging = false;

        if (interactive) {
            if (delete_armed && frame.hot(delete_box)) {
                result.deleted = true;
            } else if (!delete_armed && frame.hot(box)) {
                result.pressed = true;
            }
        }
    }

    const bool hot = interactive && frame.hot(box);

    frame.approach(state.hover, {
                                    .target = hot && !over_delete ? 1.0f : 0.0f,
                                    .speed = hover_speed,
                                });

    const bool held = interactive && frame.mouse_down &&
                      frame.pressed_id == id && !over_delete;

    frame.approach(state.press,
                   {.target = held ? 1.0f : 0.0f, .speed = card_press_speed});

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        state.dragging = false;
    }

    return {.over_delete = over_delete, .delete_box = delete_box};
}
} // namespace

card_result card(frame_state &frame, widget_id id, const rect &box,
                 const card_style &style) {
    widget_state &state = frame.state(id);
    card_result result;
    const float opacity = std::clamp(style.opacity, 0.0f, 1.0f);
    const bool enabled = !style.disabled;

    const auto fade = [opacity](const color &value) {
        return value.scaled_alpha(opacity);
    };

    const card_feedback feedback =
        update_card_interaction(frame, state, id, box, style, result);

    const bool over_delete = feedback.over_delete;
    const rect &delete_box = feedback.delete_box;

    const corners radius = uniform_corners(theme::card_radius);
    color line = theme::border;

    if (style.selected) {
        line = theme::accent;
    } else if (state.press > 0.0f) {
        line = mix(line, theme::accent_deep, state.press);
    } else {
        line = mix(line, theme::border_hover, state.hover);
    }

    if (!enabled) {
        line = theme::border;
    }

    frame.draw->fill_gradient(box, fade(theme::card_top), fade(theme::surface),
                              radius);

    if (style.image != gpu::texture_none) {
        image_style picture;
        picture.radius = uniform_corners(theme::card_radius);

        picture.tint = (enabled ? color{.r = 255, .g = 255, .b = 255, .a = 255}
                                : color{.r = 255, .g = 255, .b = 255, .a = 115})

                           .scaled_alpha(opacity);

        frame.draw->image(style.image, box, picture, style.image_aspect);
    }

    if (state.hover > 0.0f) {
        frame.draw->fill_rounded(
            box.inset(theme::stroke),
            color{
                .r = 255,
                .g = 255,
                .b = 255,
                .a = static_cast<std::uint8_t>(state.hover * 0.16f * 255.0f *
                                               opacity),
            },
            uniform_corners(theme::card_radius - theme::stroke));
    }

    if (state.press > 0.0f) {
        frame.draw->fill_rounded(
            box.inset(theme::stroke),
            color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(state.press * 0.24f * 255.0f *
                                               opacity),
            },
            uniform_corners(theme::card_radius - theme::stroke));
    }

    if (!style.name.empty()) {
        const float bar_height = 28.0f;

        const rect bar{
            .x = box.x + theme::stroke,
            .y = box.bottom() - theme::stroke - bar_height,
            .w = box.w - (theme::stroke * 2.0f),
            .h = bar_height,
        };

        const corners bar_radius{
            .top_left = 0.0f,
            .top_right = 0.0f,
            .bottom_right = theme::card_radius - theme::stroke,
            .bottom_left = theme::card_radius - theme::stroke,
        };

        frame.draw->fill_rounded(bar, fade(theme::card_bar), bar_radius);

        frame.draw->fill(
            {.x = bar.x, .y = bar.y, .w = bar.w, .h = theme::stroke},
            fade(theme::card_bar_line));

        text_style name_style = make_text_style(
            theme::card_name_size, fade(theme::body_text), text_align::Center);

        name_style.line_height = bar_height;

        frame.text->draw(*frame.draw, style.name,
                         bar.inset(4.0f, 0.0f, 4.0f, 0.0f), name_style);
    }

    if (style.plus) {
        text_style plus_style =
            make_text_style(56, fade(rgb(0xB23A46)), text_align::Center);

        plus_style.line_height = box.h;
        frame.text->draw(*frame.draw, "+", box, plus_style);
    }

    frame.draw->stroke(box, fade(line), radius, theme::stroke);

    if (style.deletable && enabled) {
        const corners delete_radius = uniform_corners(theme::control_radius);
        color face = theme::accent_press;
        color cross = theme::body_text;

        if (over_delete) {
            face = theme::accent;
            cross = theme::on_accent;
        }

        frame.draw->fill_rounded(delete_box, fade(face), delete_radius);

        frame.draw->stroke(delete_box, fade(theme::accent_deep), delete_radius,
                           theme::stroke);

        label_centered(frame, delete_box, "\xC3\x97", 16, fade(cross));
    }

    return result;
}

void modal_backdrop(frame_state &frame, float opacity) {
    frame.draw->fill(frame.viewport,
                     theme::dim.scaled_alpha(std::clamp(opacity, 0.0f, 1.0f)));
}

float scroll_area(frame_state &frame, widget_id id, const rect &box,
                  float content_height) {
    widget_state &state = frame.state(id);

    const scroll_metrics metrics = scroll_metrics_for(box, content_height);

    const float offset =
        update_scroll(frame, id, state, box, metrics, scroll_scope::Region);

    frame.draw->push_clip(box);
    ++frame.scroll_depth;

    return offset;
}

void scroll_area_end(frame_state &frame, widget_id id, const rect &box,
                     const scroll_view &view, float opacity) {
    // Pop only while a `scroll_area` is open: a region that returned early and
    // never ran its end would otherwise unbalance the clip stack and clip every
    // later region. `scroll_area` and `scroll_area_end` must stay in one scope
    // with no early return between them.
    if (frame.scroll_depth > 0) {
        frame.draw->pop_clip();
        --frame.scroll_depth;
    }

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const scroll_metrics metrics = scroll_metrics_for(box, view.content_height);

    if (metrics.maximum <= 0.0f) {
        return;
    }

    widget_state &state = frame.state(id);

    const bool hot = frame.interactive && !frame.blocked &&
                     scrollbar_hit_rect(metrics, frame.touch.finger_down)
                         .contains(frame.mouse);

    paint_scrollbar(*frame.draw, metrics,
                    {
                        .offset = view.offset,
                        .alpha = alpha,
                        .hot = hot,
                        .dragging = state.dragging,
                    });
}

void scroll_reset(frame_state &frame, widget_id id) {
    widget_state &state = frame.state(id);

    state.scroll = 0.0f;
    state.scroll_shown = 0.0f;

    // A window can close the instant its scrollbar thumb is grabbed: dropping
    // the drag and its grip here stops a stale thumb from following a pointer
    // that no longer scrolls anything once the region is gone.
    state.dragging = false;
    state.scroll_grab = 0.0f;
}

void text_reset(frame_state &frame, widget_id id) {
    // The single-line field and the multi-line area share these widget_state
    // fields, so one reset serves both: `scroll_reset` clears the offset along
    // with any drag left hanging (a selection drag on a field, a thumb grab on
    // a region), and folding the caret back also collapses the selection.
    scroll_reset(frame, id);

    widget_state &state = frame.state(id);

    state.caret = 0;
    state.anchor = 0;

    // The undo history is left standing on purpose: the text area validates it
    // lazily and clears it the frame the screen binds a different buffer, so a
    // rebind cannot replay the previous entry's text, and a single-line field
    // keeps no history to begin with.
}

void scroll_reveal(frame_state &frame, widget_id id, const rect &view,
                   float content_height, const rect &item) {
    widget_state &state = frame.state(id);

    const float maximum = std::max(0.0f, content_height - view.h);

    if (maximum <= 0.0f) {
        state.scroll = 0.0f;
        state.scroll_shown = 0.0f;
        return;
    }

    // `item` is handed in already drawn at this region's current offset, the
    // same space the pointer uses, so it is short of the top when its top sits
    // above the view and short of the bottom when its bottom runs past it. Each
    // case moves by exactly the overlap; nothing eases, so the reveal lands in
    // one frame and reads only this widget's own state.
    float offset = std::clamp(state.scroll_shown, 0.0f, maximum);

    if (item.y < view.y) {
        offset -= view.y - item.y;
    } else if (item.bottom() > view.bottom()) {
        offset += item.bottom() - view.bottom();
    }

    offset = std::clamp(offset, 0.0f, maximum);

    state.scroll = offset;
    state.scroll_shown = offset;
}
} // namespace manotete::engine::ui
