#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;

namespace theme = engine::ui::theme;

constexpr float summary_gap = 14.0F;
constexpr float summary_line = 26.0F;
constexpr float summary_spacing = 24.0F;
constexpr float scroll_gap = 16.0F;
constexpr float scroll_padding = 16.0F;
constexpr float scroll_radius = 12.0F;
constexpr float card_width = 160.0F;
constexpr float card_height = 240.0F;
constexpr float card_margin = 12.0F;
constexpr float name_bar_height = 28.0F;
constexpr int empty_gap = 24;
constexpr float observer_button_height = 46.0F;
constexpr float observer_button_gap = 12.0F;

engine::ui::text_style summary_style() {
    return engine::ui::make_text_style(theme::body_size, theme::secondary,
                                       engine::ui::text_align::Left,
                                       summary_line);
}

void draw_summary(frame_state &frame, const net::session &current,
                  const engine::ui::point &at) {
    const std::string players_text =
        format_room_count(static_cast<unsigned>(current.people_count()),
                          static_cast<unsigned>(current.capacity));

    const std::array<std::string_view, 3> values = {
        current.room_name,
        current.map_name,
        players_text,
    };

    const engine::ui::text_style style = summary_style();

    const float right =
        std::min(at.x + 1240.0F, static_cast<float>(frame.dp_width));

    float x = at.x;

    for (const std::string_view &value : values) {
        if (x >= right) {
            break;
        }

        frame.text->draw(*frame.draw, value,
                         {.x = x, .y = at.y, .w = right - x, .h = summary_line},
                         style);

        x += frame.text->measure(value, style) + summary_spacing;
    }
}

/** The colour a role card tints its name with. */
engine::ui::color role_tint(const net::playable_role &role) {
    return {
        .r = role.color.at(0),
        .g = role.color.at(1),
        .b = role.color.at(2),
        .a = 255,
    };
}

/** Draws one role card with its image contained inside the card; returns
    whether it was clicked. */
bool draw_role_card(frame_state &frame, widget_id id, const rect &box,
                    const image &asset, std::string_view name,
                    const engine::ui::color &tint, bool disabled) {
    engine::ui::widget_state &state = frame.state(id);

    const engine::ui::corners radius =
        engine::ui::uniform_corners(theme::card_radius);

    const bool hot = !disabled && frame.hot(box);

    frame.approach(state.hover, engine::ui::glide{
                                    .target = hot ? 1.0F : 0.0F,
                                    .speed = 8.0F,
                                });

    const bool held = !disabled && frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, engine::ui::glide{
                                    .target = held ? 1.0F : 0.0F,
                                    .speed = engine::ui::card_press_speed,
                                });

    bool pressed = false;

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        pressed = frame.hot(box);
    }

    engine::ui::color line = theme::border;

    if (disabled) {
        line = engine::ui::rgb(0x24242B);
    } else if (state.press > 0.0F) {
        line = engine::ui::mix(line, theme::accent_deep, state.press);
    } else {
        line = engine::ui::mix(line, theme::border_hover, state.hover);
    }

    const rect content = box.inset(theme::stroke);

    frame.draw->fill_gradient(content, theme::card_top, theme::surface, radius);

    if (asset.texture != engine::gpu::texture_none) {
        engine::ui::image_style picture;

        picture.radius =
            engine::ui::uniform_corners(theme::card_radius - theme::stroke);

        picture.cover = false;

        picture.tint =
            engine::ui::color{.r = 255, .g = 255, .b = 255, .a = 255};

        frame.draw->image(asset.texture, contain_box(content, asset.aspect()),
                          picture, 0.0F);
    }

    if (state.hover > 0.0F) {
        frame.draw->fill_rounded(
            content,
            engine::ui::color{
                .r = 255,
                .g = 255,
                .b = 255,
                .a = static_cast<std::uint8_t>(state.hover * 40.0F),
            },
            radius);
    }

    if (state.press > 0.0F) {
        frame.draw->fill_rounded(
            content,
            engine::ui::color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(state.press * 61.0F),
            },
            radius);
    }

    const float bar_top = content.bottom() - name_bar_height;

    const engine::ui::corners bar_radius{
        .top_left = 0.0F,
        .top_right = 0.0F,
        .bottom_right = theme::card_radius - theme::stroke,
        .bottom_left = theme::card_radius - theme::stroke,
    };

    frame.draw->fill_rounded(
        {.x = content.x, .y = bar_top, .w = content.w, .h = name_bar_height},
        theme::card_bar, bar_radius);

    frame.draw->fill(
        {
            .x = content.x,
            .y = bar_top - theme::stroke,
            .w = content.w,
            .h = theme::stroke,
        },
        theme::card_bar_line);

    engine::ui::text_style name_style;
    name_style.size = theme::card_name_size;
    name_style.tint = tint;
    name_style.align = text_align::Center;
    name_style.line_height = name_bar_height;

    frame.text->draw(*frame.draw, name,
                     {
                         .x = content.x + 4.0F,
                         .y = bar_top,
                         .w = content.w - 8.0F,
                         .h = name_bar_height,
                     },
                     name_style);

    if (disabled) {
        frame.draw->fill_rounded(
            content, engine::ui::color{.r = 0, .g = 0, .b = 0, .a = 140},
            radius);
    }

    frame.draw->stroke(box, line, radius, theme::stroke);

    return pressed;
}

/** The texture of a role preview, empty until it is uploaded. */
image role_image(core::state &game, const net::playable_role &role) {
    image result;

    if (role.preview.empty()) {
        return result;
    }

    result.texture = game.assets->texture(role.preview);

    if (result.texture == engine::gpu::texture_none) {
        return result;
    }

    const std::pair<int, int> size = game.gpu->texture_size(result.texture);
    result.width = size.first;
    result.height = size.second;

    return result;
}

void claim(core::state &game, const net::playable_role &role) {
    if (!net::claim_role(game, role)) {
        return;
    }

    play::reset(game);
    core::set_screen(game, core::screen::Loading);
}
} // namespace

void draw_role_select(core::state &game) {
    frame_state &frame = game.ui->frame();
    net::session *current = game.session.get();
    bool leaving = false;

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (current == nullptr) {
        core::set_screen(game, core::screen::Menu);
        return;
    }

    if (current->current_stage != net::stage::Closed) {
        net::enter_room(game);
    }

    if (current->current_stage == net::stage::Playing) {
        play::reset(game);
        core::set_screen(game, core::screen::PlayState);
        leaving = true;
    } else if (current->claim_requested &&
               current->current_stage != net::stage::Preview) {
        core::set_screen(game, core::screen::Loading);
        leaving = true;
    }

    if (leaving) {
        frame.interactive = false;
    }

    if (game.role_view == nullptr) {
        game.role_view = std::make_unique<role_select_state>();
    }

    if (page_header(frame,
                    engine::i18n::tr(engine::i18n::key::roleSelectTitle)) &&
        !leaving) {
        core::set_screen(game, core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        core::set_screen(game, core::screen::Menu);
    }

    const rect body = page_area(frame);
    const float summary_top = body.y + header_height + summary_gap;

    draw_summary(frame, *current, {.x = body.x, .y = summary_top});

    const rect scroll{
        .x = body.x,
        .y = summary_top + summary_line + scroll_gap,
        .w = body.w,
        .h = body.bottom() - summary_top - summary_line - scroll_gap -
             observer_button_height - observer_button_gap,
    };

    frame.draw->fill_rounded(scroll, theme::panel,
                             engine::ui::uniform_corners(scroll_radius));

    frame.draw->stroke(scroll, theme::border,
                       engine::ui::uniform_corners(scroll_radius),
                       theme::stroke);

    const float frame_inset = theme::stroke + scroll_padding;

    const std::vector<net::playable_role> roles = net::playable_roles(game);
    const float card_outer = card_width + (theme::stroke * 2.0F);
    const float card_outer_height = card_height + (theme::stroke * 2.0F);
    const float step_x = card_outer + card_margin;
    const float step_y = card_outer_height + card_margin;

    const float full_width = scroll.w - (frame_inset * 2.0F);

    const int probe_columns =
        std::max(static_cast<int>(full_width / step_x), 1);

    const int probe_rows =
        roles.empty() ? 0
                      : (static_cast<int>(roles.size()) + probe_columns - 1) /
                            probe_columns;

    // The scrollbar paints inside the panel, so a grid that scrolls is measured
    // again at the gutter-free width; fewer columns only add rows, so the
    // second pass is final.
    const float grid_width =
        engine::ui::widget_detail::scroll_content_width(
            scroll, static_cast<float>(probe_rows) * step_y) -
        (frame_inset * 2.0F);

    const int columns = std::max(static_cast<int>(grid_width / step_x), 1);

    const int rows =
        roles.empty()
            ? 0
            : (static_cast<int>(roles.size()) + columns - 1) / columns;

    const float grid_height = static_cast<float>(rows) * step_y;

    const rect content{
        .x = scroll.x + frame_inset,
        .y = scroll.y + frame_inset,
        .w = grid_width,
        .h = scroll.h - (frame_inset * 2.0F),
    };

    const engine::ui::widget_id scroll_id = widget_key("role-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, scroll, grid_height);

    for (std::size_t index = 0; index < roles.size(); ++index) {
        const int column = static_cast<int>(index) % columns;
        const int row = static_cast<int>(index) / columns;

        const rect card{
            .x = content.x + (static_cast<float>(column) * step_x),
            .y = content.y + (static_cast<float>(row) * step_y) - offset,
            .w = card_outer,
            .h = card_outer_height,
        };

        const net::playable_role &role = roles.at(index);

        if (draw_role_card(frame, widget_key("role-card", index), card,
                           role_image(game, role), role.name, role_tint(role),
                           role.taken)) {
            claim(game, role);
        }
    }

    if (roles.empty()) {
        label(frame,
              {
                  .x = content.x,
                  .y = content.y + static_cast<float>(empty_gap),
                  .w = content.w,
                  .h = summary_line,
              },
              engine::i18n::tr(engine::i18n::key::roleSelectEmpty),
              theme::body_size, theme::secondary, text_align::Center);
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, scroll,
        {.content_height = grid_height, .offset = offset});

    const std::string_view observer_label =
        engine::i18n::tr(engine::i18n::key::roleSelectObserver);

    const float observer_width =
        std::max(260.0F, button_width(frame, observer_label,
                                      {.size = theme::body_size}));

    const rect observer_box{
        .x = body.right() - observer_width,
        .y = body.bottom() - observer_button_height,
        .w = observer_width,
        .h = observer_button_height,
    };

    engine::ui::button_style observer_style;
    observer_style.font_size = theme::body_size;

    if (!leaving &&
        engine::ui::button(frame, widget_key("role-observer"), observer_box,
                           observer_label, observer_style) &&
        net::observe_room(game)) {
        play::reset(game);
        core::set_screen(game, core::screen::Loading);
    }
}
} // namespace manotete::game::ui
