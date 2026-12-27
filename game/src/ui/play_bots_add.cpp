#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_bots_layout.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
constexpr float bots_add_window_width = 520.0F;

/// The add window grew past the unframed list's height so the framed role list
/// keeps the old visible row count once the top gap and the frame's padding
/// moved in.
constexpr float bots_add_window_height = 456.0F;

constexpr float bots_dot_size = 12.0F;

/// The gap between the framed role list and the denial line below it in the
/// add window.
constexpr float bots_list_denial_gap = 12.0F;

std::string_view bot_denial_label(net::bot_add_reason reason) {
    switch (reason) {
    case net::bot_add_reason::NotEnabled:
        return engine::i18n::tr(key::botsDeniedNotEnabled);
    case net::bot_add_reason::NoConfig:
        return engine::i18n::tr(key::botsDeniedNoConfig);
    case net::bot_add_reason::Capacity:
        return engine::i18n::tr(key::botsDeniedCapacity);
    case net::bot_add_reason::CharacterUnavailable:
        return engine::i18n::tr(key::botsDeniedUnavailable);
    case net::bot_add_reason::NotAdmin:
        return engine::i18n::tr(key::botsDeniedNotAdmin);
    default:
        return {};
    }
}
} // namespace

/// The room's answer to the last add arrives here: an acceptance closes the
/// window, a refusal shows its reason until the next attempt.
/// @param session_data Session state being initialized or restored.
void play_view::handle_add_result(net::session &session_data) {
    play_view &state = *this;

    if (!session_data.context().bot_result_seen) {
        return;
    }

    session_data.context().bot_result_seen = false;

    if (session_data.context().bot_result == net::bot_add_reason::None) {
        state.bots_denial() = net::bot_add_reason::None;
        state.bots_add_pending() = false;
        state.bots_add_open() = false;

        return;
    }

    state.bots_denial() = session_data.context().bot_result;
    state.bots_add_pending() = false;
}

/// Draws the framed role list; a row submits its role through the driver, which
/// is why the list needs the driver as well as the roles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param roles Read-only std::vector<net::playable_role> borrowed for the
/// call.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param list_box Bounding rectangle of the scrolling list.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_role_rows(frame &frame,
                               const std::vector<net::playable_role> &roles,
                               play::room_driver *driver, const rect &list_box,
                               bool ready, float opacity) {
    play_view &state = *this;
    play_shared_helpers::draw_pane_face(frame, list_box, opacity);

    const rect inner = list_box.inset(bots_list_padding);

    const float stride = engine::ui::row_height + bots_row_gap;
    const float list_content = stride * static_cast<float>(roles.size());

    // The bar's band comes off the rows only while the list scrolls: a library
    // of two roles spends every dp on their names.
    const float row_width =
        engine::ui::scroll_content_width(inner, list_content);

    const widget_id list_scroll = widget_key("play-bots-add-scroll");

    const float offset =
        frame.scrolling().scroll_area(list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (std::size_t index = 0; index < roles.size(); ++index) {
        const net::playable_role &role = roles.at(index);

        const rect row_box{
            .x = inner.x,
            .y = y,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        const widget_id row_id = widget_key("play-bots-add-row", index);

        const bool choosable = ready && driver != nullptr &&
                               !state.bots_add_pending() &&
                               !(role.unique && role.taken);

        const bool pressed = play_shared_helpers::draw_row_face(
            frame, row_id, row_box, choosable, false, opacity);

        if (pressed && ready && driver != nullptr &&
            !state.bots_add_pending() && !(role.unique && role.taken)) {
            state.bots_denial() = net::bot_add_reason::None;
            state.bots_add_pending() = true;
            driver->submit_bot_add(role);
        }

        const rect dot{
            .x = row_box.x + bots_text_padding,
            .y = row_box.y + ((engine::ui::row_height - bots_dot_size) * 0.5F),
            .w = bots_dot_size,
            .h = bots_dot_size,
        };

        frame.surfaces().draw().fill_rounded(
            dot,
            engine::ui::color{
                .r = role.color.at(0),
                .g = role.color.at(1),
                .b = role.color.at(2),
                .a = 255,
            }
                .scaled_alpha(opacity),
            engine::ui::uniform_corners(theme::control_radius));

        text_style name_style = engine::ui::make_text_style(
            theme::body_size,
            (choosable ? theme::body_text : theme::secondary)
                .scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        name_style.ellipsis = true;

        const float text_left = dot.right() + bots_pane_gap;

        const float text_width =
            row_box.right() - bots_text_padding - text_left;

        frame.surfaces().text().draw(
            frame.surfaces().draw(), role.name,
            {.x = text_left, .y = row_box.y, .w = text_width, .h = row_box.h},
            name_style);

        y += stride;
    }

    frame.scrolling().scroll_area_end(
        list_scroll, inner, {.content_height = list_content, .offset = offset},
        opacity);
}

/// The Close button of the add window, so its footer reads like the one the
/// role list and the conversation window draw.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param footer Footer rectangle or button identifiers of the dialog.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @param ready True when the action is enabled and acknowledged.
void play_view::draw_add_footer(frame &frame, const rect &footer, float opacity,
                                bool ready) {
    play_view &state = *this;
    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box = button_box(
        frame, {.x = footer.x, .y = footer.y}, close_label,
        {.size = theme::body_size, .height = theme::modal_footer_height});

    button_style close_style;
    close_style.alpha = opacity;

    if (frame.buttons().button(widget_key("play-bots-add-close"), close_box,
                               close_label, close_style) &&
        ready) {
        state.bots_add_open() = false;
    }
}

void play_view::draw_bots_add_window(core::game &game, frame &frame,
                                     bool open) {
    play_view &state = *this;
    const float opacity = state.bots_add().alpha();

    const bool ready = open && state.bots_add().revealed();

    const dialog_window shell{frame,
                              {
                                  .width = bots_add_window_width,
                                  .height = bots_add_window_height,
                                  .margin = play_modal_margin,
                              },
                              engine::i18n::tr(key::botsAddTitle),
                              opacity,
                              ready};

    const rect area = shell.content();

    if (game.session() == nullptr) {
        return;
    }

    net::session &session_data = *game.session();

    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    state.handle_add_result(session_data);

    const std::vector<net::playable_role> roles = game.playable_roles();

    const rect footer = shell.footer_box();

    // The body starts under the title divider, so the framed role list never
    // touches it, and ends one footer gap above the Close button.
    const float body_top = area.y + bots_window_top_gap;

    const rect body{
        .x = area.x,
        .y = body_top,
        .w = area.w,
        .h = footer.y - bots_footer_gap - body_top,
    };

    const std::string_view denial = bot_denial_label(state.bots_denial());

    text_style denial_style;

    float denial_height = 0.0F;

    if (!denial.empty()) {
        denial_style = engine::ui::make_text_style(
            theme::small_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, 0.0F);

        denial_style.wrap = true;

        denial_height = frame.surfaces().text().measure_height(
            denial, denial_style, body.w);
    }

    const float denial_block =
        denial.empty() ? 0.0F : denial_height + bots_list_denial_gap;

    const rect list_box{
        .x = body.x,
        .y = body.y,
        .w = body.w,
        .h = body.h - denial_block,
    };

    state.draw_role_rows(frame, roles, driver, list_box, ready, opacity);

    if (!denial.empty()) {
        frame.surfaces().text().draw(
            frame.surfaces().draw(), denial,
            {
                .x = body.x,
                .y = list_box.bottom() + bots_list_denial_gap,
                .w = body.w,
                .h = denial_height,
            },
            denial_style);
    }

    state.draw_add_footer(frame, footer, opacity, ready);
}
} // namespace manotete::game::ui
