#include "mano/game/ui/cards.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/draw_list.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/drag_list.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui {

namespace {

using engine::gpu::texture_id;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::image_style;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float hover_speed = 8.0f;
constexpr float delete_margin = 6.0f;
constexpr float delete_size = 26.0f;
constexpr float name_bar_height = 28.0f;
constexpr float name_bar_inset = 4.0f;
constexpr float plus_mark_size = 56.0f;
constexpr int card_name_size = 18;

constexpr float dialog_panel_width = 460.0f;
constexpr float dialog_text_gap = 8.0f;
constexpr float dialog_footer_gap = 16.0f;

const color plus_mark_color = engine::ui::rgb(0xB23A46);
const color delete_active = engine::ui::rgb(0x5E0A10);
const color disabled_border = engine::ui::rgb(0x24242B);

/** Blends a base color toward its hover and press colors. */
color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    const color value = engine::ui::mix(base, hover, hover_amount);

    return engine::ui::mix(value, press, press_amount);
}

/** The widgets of one card that keep their own hover and press state. */
enum class card_widget : std::size_t { Body, Delete, Plus, Count };

/** Keys one card widget by list family and index, so the grid does not build a
    temporary name string for every visible card each frame. */
widget_id card_widget_key(std::string_view family, std::size_t index,
                          card_widget part) {
    constexpr std::size_t stride = static_cast<std::size_t>(card_widget::Count);

    return widget_key(family, index * stride + static_cast<std::size_t>(part));
}

rect card_slot(const rect &area, std::size_t index, std::size_t columns,
               const card_grid_style &style) {
    const std::size_t column = columns > 0 ? index % columns : 0;
    const std::size_t row = columns > 0 ? index / columns : index;

    return {area.x + static_cast<float>(column) * (style.width + style.gap),
            area.y + static_cast<float>(row) * (style.height + style.gap),
            style.width, style.height};
}

text_style name_style(const color &tint) {
    return engine::ui::make_text_style(card_name_size, tint, text_align::Center,
                                       name_bar_height);
}

rect contain_rect(const rect &content, float aspect) {
    if (aspect <= 0.0f) {
        return content;
    }

    float width = content.w;
    float height = content.w / aspect;

    if (height > content.h) {
        height = content.h;
        width = content.h * aspect;
    }

    width = std::max(1.0f, std::floor(width));
    height = std::max(1.0f, std::floor(height));

    return {content.x + (content.w - width) * 0.5f,
            content.y + (content.h - height) * 0.5f, width, height};
}

void draw_image(frame_state &frame, const rect &content, const card_view &card,
                float opacity) {
    if (card.image == engine::gpu::texture_none) {
        return;
    }

    image_style style;

    style.radius =
        corners{engine::ui::theme::card_radius - engine::ui::theme::stroke};

    style.tint =
        color{255, 255, 255, static_cast<std::uint8_t>(opacity * 255.0f)};

    if (card.fit == card_fit::Cover) {
        style.cover = true;
        frame.draw->image(card.image, content, style, card.image_aspect);

        return;
    }

    style.cover = false;

    const rect target =
        card.fit == card_fit::Contain
            ? contain_rect(content.inset(engine::ui::theme::stroke),
                           card.image_aspect)
            : content;

    frame.draw->image(card.image, target, style, card.image_aspect);
}

void draw_name_bar(frame_state &frame, const rect &box, const card_view &card,
                   float opacity) {
    if (card.name.empty()) {
        return;
    }

    const rect content = box.inset(engine::ui::theme::stroke);
    const float line_y = content.bottom() - name_bar_height - 1.0f;
    const rect bar{content.x, line_y + 1.0f, content.w, name_bar_height};

    const corners radius{0.0f, 0.0f, engine::ui::theme::card_radius - 1.0f,
                         engine::ui::theme::card_radius - 1.0f};

    frame.draw->fill_rounded(
        bar, fade_color(engine::ui::theme::card_bar, opacity), radius);

    frame.draw->fill({bar.x, line_y, bar.w, 1.0f},
                     fade_color(engine::ui::theme::card_bar_line, opacity));

    frame.text->draw(*frame.draw, card.name,
                     bar.inset(name_bar_inset, 0.0f, name_bar_inset, 0.0f),
                     name_style(fade_color(card.name_tint, opacity)));
}

void draw_delete_button(frame_state &frame, widget_id id, const rect &content,
                        widget_state &state, bool enabled, float opacity) {
    const rect box{content.right() - delete_margin - delete_size,
                   content.y + delete_margin, delete_size, delete_size};

    const bool hot = enabled && frame.hot(box);

    state.hovered = hot;

    frame.approach(state.hover, hot ? 1.0f : 0.0f, hover_speed);

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, held && enabled ? 1.0f : 0.0f,
                   engine::ui::card_press_speed);

    const color face =
        with_state(engine::ui::theme::accent_press, engine::ui::theme::accent,
                   delete_active, state.hover, state.press);

    const color cross =
        with_state(engine::ui::theme::body_text, engine::ui::theme::on_accent,
                   engine::ui::theme::on_accent, state.hover, state.press);

    const corners radius{engine::ui::theme::control_radius};

    frame.draw->fill_rounded(box, fade_color(face, opacity), radius);

    frame.draw->stroke(box, fade_color(engine::ui::theme::accent_deep, opacity),
                       radius, engine::ui::theme::stroke);

    text_style style = engine::ui::make_text_style(
        19, fade_color(cross, opacity), text_align::Center, box.h);

    frame.text->draw(*frame.draw, "\xC3\x97", box, style);
}

void draw_card_frame(frame_state &frame, const rect &box, const card_view &card,
                     widget_state &state, float opacity, bool plus) {
    const corners radius{engine::ui::theme::card_radius};
    const rect content = box.inset(engine::ui::theme::stroke);
    const corners inner{engine::ui::theme::card_radius - 1.0f};

    color line = engine::ui::theme::border;

    if (card.selected) {
        line = engine::ui::theme::accent;
    } else if (state.press > 0.0f) {
        line =
            engine::ui::mix(line, engine::ui::theme::accent_deep, state.press);
    } else {
        line =
            engine::ui::mix(line, engine::ui::theme::border_hover, state.hover);
    }

    if (card.disabled) {
        line = disabled_border;
    }

    frame.draw->fill_gradient(
        box, fade_color(engine::ui::theme::card_top, opacity),
        fade_color(engine::ui::theme::surface, opacity), radius);

    draw_image(frame, content, card, card.disabled ? opacity * 0.45f : opacity);

    if (state.hover > 0.0f) {
        frame.draw->fill_rounded(
            content,

            color{255, 255, 255,
                  static_cast<std::uint8_t>(state.hover * 0.16f * 255.0f *
                                            opacity)},

            inner);
    }

    if (state.press > 0.0f) {
        frame.draw->fill_rounded(
            content,

            color{0, 0, 0,
                  static_cast<std::uint8_t>(state.press * 0.24f * 255.0f *
                                            opacity)},

            inner);
    }

    draw_name_bar(frame, box, card, opacity);

    if (plus) {
        text_style style = engine::ui::make_text_style(
            static_cast<int>(plus_mark_size),
            fade_color(plus_mark_color, opacity), text_align::Center, box.h);

        frame.text->draw(*frame.draw, "+", box, style);
    }

    frame.draw->stroke(box, fade_color(line, opacity), radius,
                       engine::ui::theme::stroke);
}

text_style dialog_text_style() {
    text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::body_text, text_align::Left, 24.0f);

    style.wrap = true;

    return style;
}

float dialog_panel_height(frame_state &frame, std::string_view text) {
    constexpr float inset = dialog_padding + engine::ui::theme::stroke;
    const float content_width = dialog_panel_width - inset * 2.0f;

    const float text_height =
        frame.text->measure_height(text, dialog_text_style(), content_width);

    return dialog_content_top + dialog_text_gap + text_height +
           dialog_footer_gap + engine::ui::theme::modal_footer_height + inset;
}

card_dialog_action draw_dialog(frame_state &frame, float opacity,
                               bool interactive, std::string_view title,
                               std::string_view text, std::string_view confirm,
                               bool cancel, bool confirm_primary) {
    const float height = dialog_panel_height(frame, text);

    const rect box{(frame.dp_width - dialog_panel_width) * 0.5f,
                   (frame.dp_height - height) * 0.5f, dialog_panel_width,
                   height};

    frame.draw->fill(
        frame.viewport,
        engine::ui::theme::dim.with_alpha(static_cast<std::uint8_t>(
            static_cast<float>(engine::ui::theme::dim.a) * opacity)));

    std::optional<input_block> guard;

    if (!interactive) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(frame, box, title, opacity);
    text_style style = dialog_text_style();

    style.tint = style.tint.scaled_alpha(opacity);

    const float text_height =
        frame.text->measure_height(text, style, content.w);

    frame.text->draw(
        *frame.draw, text,
        {content.x, content.y + dialog_text_gap, content.w, text_height},

        style);

    const rect footer{content.x,
                      content.y + dialog_text_gap + text_height +
                          dialog_footer_gap,
                      content.w, engine::ui::theme::modal_footer_height};

    if (!cancel) {
        engine::ui::button_style primary;
        primary.primary = confirm_primary;
        primary.alpha = opacity;

        const bool pressed =
            engine::ui::button(frame, widget_key("panel-dialog-confirm"),
                               footer, confirm, primary);

        if (interactive && enter_pressed(frame)) {
            return card_dialog_action::Confirm;
        }

        if (interactive && escape_pressed(frame)) {
            return card_dialog_action::Cancel;
        }

        return pressed ? card_dialog_action::Confirm : card_dialog_action::None;
    }

    const dialog_action action = dialog_footer(
        frame, footer, confirm,
        engine::i18n::tr(engine::i18n::key::commonCancel), confirm_primary,
        true, opacity, widget_key("panel-dialog-confirm"),
        widget_key("panel-dialog-cancel"));

    if (interactive && enter_pressed(frame)) {
        return card_dialog_action::Confirm;
    }

    if (interactive && escape_pressed(frame)) {
        return card_dialog_action::Cancel;
    }

    switch (action) {
    case dialog_action::Confirm:
        return card_dialog_action::Confirm;
    case dialog_action::Cancel:
        return card_dialog_action::Cancel;
    case dialog_action::None:
        break;
    }

    return card_dialog_action::None;
}

} // namespace

color fade_color(const color &value, float opacity) {
    return value.with_alpha(static_cast<std::uint8_t>(
        static_cast<float>(value.a) * std::clamp(opacity, 0.0f, 1.0f)));
}

bool message_modal_closed(const fade &modal) {
    return modal.target <= 0.0f && modal.settled();
}

card_grid_layout measure_card_grid(const rect &area, std::size_t count,
                                   bool plus, const card_grid_style &style) {
    card_grid_layout layout;
    const float stride = style.width + style.gap;

    if (stride > 0.0f) {
        layout.columns = static_cast<std::size_t>(std::max(
            1, static_cast<int>(std::floor((area.w + style.gap) / stride))));
    }

    const std::size_t total = count + (plus ? 1u : 0u);

    layout.rows =
        layout.columns > 0 ? (total + layout.columns - 1) / layout.columns : 0;

    layout.height =
        static_cast<float>(layout.rows) * (style.height + style.gap);

    return layout;
}

card_grid_result draw_card_grid(frame_state &frame, std::string_view family,
                                const rect &area,
                                const std::vector<card_view> &cards,
                                std::string_view plus_label,
                                const card_grid_style &style,
                                reorder_list_view *reorder, float opacity) {
    card_grid_result result;

    if (cards.empty() && plus_label.empty()) {
        return result;
    }

    const card_grid_layout layout =
        measure_card_grid(area, cards.size(), !plus_label.empty(), style);

    const bool dragging = reorder != nullptr && drag_list_active(*reorder);

    const std::size_t dragged =
        dragging ? drag_list_dragged(*reorder) : no_card;

    std::vector<rect> cells;

    if (dragging) {
        cells.resize(cards.size());

        for (std::size_t slot = 0; slot < cards.size(); ++slot) {
            cells[slot] = card_slot(area, slot, layout.columns, style);
        }

        for (std::size_t index = 0; index < cards.size(); ++index) {
            if (index == dragged) {
                continue;
            }

            const std::size_t slot = drag_list_slot(*reorder, index);

            if (cells[slot].contains({frame.mouse.x, frame.mouse.y})) {
                drag_list_hover(*reorder, slot);

                break;
            }
        }
    }

    if (reorder != nullptr) {
        drag_list_animate(*reorder, cards.size(), frame.dt, cells);
    }

    bool touch_started = false;

    for (std::size_t index = 0; index < cards.size(); ++index) {
        if (index == dragged) {
            continue;
        }

        const card_view &card = cards[index];

        const rect box = dragging
                             ? reorder->slots[index]
                             : card_slot(area, index, layout.columns, style);

        const rect content = box.inset(engine::ui::theme::stroke);

        const widget_id body_id =
            card_widget_key(family, index, card_widget::Body);

        const widget_id delete_id =
            card_widget_key(family, index, card_widget::Delete);

        widget_state &body = frame.state(body_id);
        widget_state &remove = frame.state(delete_id);

        const bool enabled = !card.disabled;
        const bool hot = enabled && frame.hot(box);

        const bool over_delete =
            card.deletable && enabled &&

            frame.hot(rect{content.right() - delete_margin - delete_size,
                           content.y + delete_margin, delete_size,
                           delete_size});

        if (over_delete && frame.mouse_pressed && frame.pressed_id == 0 &&
            !dragging) {
            frame.pressed_id = delete_id;
        }

        if (frame.mouse_released && frame.pressed_id == delete_id) {
            frame.pressed_id = 0;

            if (over_delete) {
                result.deleted = index;
            }
        }

        body.hovered = hot;

        frame.approach(body.hover, hot && !over_delete ? 1.0f : 0.0f,
                       hover_speed);

        const bool held = frame.mouse_down && frame.pressed_id == body_id;

        frame.approach(body.press, held ? 1.0f : 0.0f,
                       engine::ui::card_press_speed);

        if (hot && !over_delete && frame.mouse_pressed &&
            frame.pressed_id == 0 && !dragging) {
            frame.pressed_id = body_id;

            if (reorder != nullptr && !frame.touch.finger_down) {
                drag_list_begin(*reorder, index, frame.mouse.x, frame.mouse.y,
                                box);
            }
        }

        if (frame.mouse_released && frame.pressed_id == body_id) {
            frame.pressed_id = 0;

            if ((reorder == nullptr || frame.touch.finger_released) &&
                frame.hot(box)) {
                result.pressed = index;
            }
        }

        if (reorder != nullptr && !dragging && !touch_started &&
            frame.touch.long_pressed && hot && !over_delete) {
            drag_list_begin_touch(*reorder, index, box);

            touch_started = true;
        }

        draw_card_frame(frame, box, card, body, opacity, false);

        if (card.deletable && enabled) {
            draw_delete_button(frame, delete_id, content, remove, enabled,
                               opacity);
        }
    }

    if (!plus_label.empty()) {
        const rect box = card_slot(area, cards.size(), layout.columns, style);
        card_view plus;
        plus.name = plus_label;
        const widget_id id = card_widget_key(family, 0, card_widget::Plus);
        widget_state &state = frame.state(id);
        const bool hot = frame.hot(box);

        state.hovered = hot;

        frame.approach(state.hover, hot ? 1.0f : 0.0f, hover_speed);

        const bool held = frame.mouse_down && frame.pressed_id == id;

        frame.approach(state.press, held ? 1.0f : 0.0f,
                       engine::ui::card_press_speed);

        if (hot && frame.mouse_pressed && frame.pressed_id == 0 && !dragging) {
            frame.pressed_id = id;
        }

        if (frame.mouse_released && frame.pressed_id == id) {
            frame.pressed_id = 0;

            if (frame.hot(box)) {
                result.plus_pressed = true;
            }
        }

        draw_card_frame(frame, box, plus, state, opacity, true);
    }

    if (dragging && dragged < cards.size()) {
        const card_view &card = cards[dragged];

        const widget_id body_id =
            card_widget_key(family, dragged, card_widget::Body);

        widget_state &state = frame.state(body_id);

        const rect box =
            drag_list_box(*reorder, {0.0f, 0.0f, style.width, style.height},

                          frame.mouse.x, frame.mouse.y);

        draw_card_frame(frame, box, card, state, opacity, false);

        if (card.deletable && !card.disabled) {
            const widget_id delete_id =
                card_widget_key(family, dragged, card_widget::Delete);

            widget_state &remove = frame.state(delete_id);

            draw_delete_button(frame, delete_id,
                               box.inset(engine::ui::theme::stroke), remove,
                               false, opacity);
        }
    }

    if (reorder != nullptr && drag_list_active(*reorder) &&
        (frame.mouse_released || frame.touch.finger_released)) {
        const std::size_t from = drag_list_dragged(*reorder);
        const std::size_t to = reorder->drop;
        const bool moved = reorder->moved;

        const std::size_t pressed = drag_list_end(*reorder);

        if (pressed != no_slot) {
            result.pressed = pressed;
        } else if (moved && from != to && from < cards.size() &&
                   to < cards.size()) {
            result.moved_from = from;
            result.moved_to = to;
        }
    }

    return result;
}

card_dialog_action draw_delete_modal(frame_state &frame, float opacity,
                                     bool interactive, std::string_view text) {
    return draw_dialog(frame, opacity, interactive,
                       engine::i18n::tr(engine::i18n::key::dialogDeleteTitle),
                       text, engine::i18n::tr(engine::i18n::key::commonDelete),
                       true, true);
}

card_dialog_action draw_package_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text,
                                      std::string_view confirm, bool cancel) {
    return draw_dialog(frame, opacity, interactive, title, text, confirm,
                       cancel, cancel);
}

card_dialog_action draw_message_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text) {
    return draw_dialog(frame, opacity, interactive, title, text,
                       engine::i18n::tr(engine::i18n::key::commonOk), false,
                       false);
}

std::string delete_confirm_text(core::state &game) {
    const char *name = nullptr;
    const char *format = nullptr;

    switch (game.delete_type) {
    case core::delete_kind::Character:
        if (game.delete_index < game.data->characters().size()) {
            name = game.data->characters()[game.delete_index].name.c_str();

            format = engine::i18n::tr(engine::i18n::key::dialogDeleteCharacter)
                         .data();
        }

        break;
    case core::delete_kind::Map:
        if (game.delete_index < game.data->maps().size()) {
            name = game.data->maps()[game.delete_index].name.c_str();

            format =
                engine::i18n::tr(engine::i18n::key::dialogDeleteMap).data();
        }

        break;

    case core::delete_kind::Expression: {
        const data::character *entry = editor::current_character(game);

        if (entry != nullptr && game.delete_index < entry->expressions.size()) {
            name = entry->expressions[game.delete_index].name.c_str();

            format = engine::i18n::tr(engine::i18n::key::dialogDeleteExpression)
                         .data();
        }

        break;
    }

    case core::delete_kind::Scene: {
        const data::map *entry = editor::current_map(game);

        if (entry != nullptr && game.delete_index < entry->scenes.size()) {
            name = entry->scenes[game.delete_index].name.c_str();

            format =
                engine::i18n::tr(engine::i18n::key::dialogDeleteScene).data();
        }

        break;
    }
    case core::delete_kind::None:
        break;
    }

    if (name == nullptr || format == nullptr) {
        return {};
    }

    char buffer[data::name_capacity + 128];
    std::snprintf(buffer, sizeof(buffer), format, name);

    return buffer;
}

} // namespace mano::game::ui
