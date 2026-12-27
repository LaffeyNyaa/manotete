#include "manotete/game/ui/lobby_join_panel.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_panel.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;

namespace theme = engine::ui::theme;

constexpr float join_panel_padding = 20.0F;
constexpr float top_gap = 12.0F;
constexpr float buttons_gap = 16.0F;
constexpr float button_gap = 10.0F;
constexpr float button_height = 40.0F;
constexpr float status_padding = 16.0F;
constexpr float line_height = 22.0F;
constexpr float join_thumbnail_size = 200.0F;
constexpr float join_thumbnail_gap = 20.0F;
constexpr float thumbnail_radius = 10.0F;
constexpr int preview_row_count = 3;

/// The height the content of a join variant needs, panel padding excluded.
/// @param variant Borrowed lobby_join_panel::join_variant supplied by the
/// caller.
/// @return Computed value in the units of the surrounding layout.
float variant_height(lobby_join_panel::join_variant variant) {
    if (variant == lobby_join_panel::join_variant::Connecting) {
        return (status_padding * 2.0F) + line_height;
    }

    if (variant == lobby_join_panel::join_variant::Failed) {
        return (status_padding * 2.0F) + line_height + buttons_gap +
               button_height;
    }

    if (variant == lobby_join_panel::join_variant::Preview) {
        return join_thumbnail_size + buttons_gap + button_height;
    }

    return 0.0F;
}

lobby_join_panel::button_pair split_buttons(const rect &content, float top) {
    const float width = (content.w - button_gap) * 0.5F;

    return {
        .first = {.x = content.x, .y = top, .w = width, .h = button_height},
        .second =
            {
                .x = content.x + width + button_gap,
                .y = top,
                .w = width,
                .h = button_height,
            },
    };
}
} // namespace

void lobby_join_panel::reset_join_view(join_state &view) {
    view.variant = static_cast<int>(lobby_join_panel::join_variant::Form);
    view.fade.current = 1.0F;
    view.fade.target = 1.0F;
    view.leave_pending = false;
    view.refreshed = false;
    view.click_timer = 0.0F;
    view.click_index = std::nullopt;
}

void lobby_join_panel::draw_connecting(frame &frame, const rect &content,
                                       float opacity) {
    screen_helpers::label(
        frame,
        {
            .x = content.x,
            .y = content.y + status_padding,
            .w = content.w,
            .h = line_height,
        },
        engine::i18n::tr(engine::i18n::key::netConnecting), theme::body_size,
        theme::secondary.scaled_alpha(opacity), text_align::Center);
}

void lobby_join_panel::draw_failed(core::game &game, join_state &view,
                                   const net::session &current,
                                   const rect &content, float opacity) {
    frame &frame = game.ui()->frame();

    const std::string_view text =
        current.context().error.empty()
            ? engine::i18n::tr(engine::i18n::key::netConnectionFailed)
            : std::string_view(current.error_text());

    screen_helpers::label_elided(frame,
                                 {
                                     .x = content.x,
                                     .y = content.y + status_padding,
                                     .w = content.w,
                                     .h = line_height,
                                 },
                                 text, theme::body_size,
                                 theme::error.scaled_alpha(opacity),
                                 text_align::Center);

    const float top =
        content.y + (status_padding * 2.0F) + line_height + buttons_gap;

    engine::ui::button_style back_style;
    back_style.alpha = opacity;

    if (frame.buttons().button(
            widget_key("join-failed-back"),
            {.x = content.x, .y = top, .w = content.w, .h = button_height},
            engine::i18n::tr(engine::i18n::key::commonBack), back_style)) {
        view.leave_pending = true;
    }
}

image lobby_join_panel::preview_thumbnail(core::game &game,
                                          const net::session &current) {
    image result;

    if (current.context().thumbnail_path.empty()) {
        return result;
    }

    result.texture = game.assets()->texture(current.context().thumbnail_path);

    if (result.texture == engine::gpu::texture_none) {
        return result;
    }

    const std::pair<int, int> size = game.gpu()->texture_size(result.texture);
    result.width = size.first;
    result.height = size.second;

    return result;
}

void lobby_join_panel::draw_thumbnail(core::game &game,
                                      const net::session &current,
                                      const rect &box, float opacity) {
    frame &frame = game.ui()->frame();

    const engine::ui::corners radius =
        engine::ui::uniform_corners(thumbnail_radius);

    frame.surfaces().draw().fill_rounded(
        box, theme::control.scaled_alpha(opacity), radius);

    const image asset = lobby_join_panel::preview_thumbnail(game, current);

    if (asset.texture == engine::gpu::texture_none) {
        screen_helpers::label(
            frame, box, engine::i18n::tr(engine::i18n::key::loadingTitle),
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Center);
    } else {
        engine::ui::image_style style;
        style.radius = radius;
        style.cover = false;

        style.tint = engine::ui::color{.r = 255, .g = 255, .b = 255, .a = 255}
                         .scaled_alpha(opacity);

        frame.surfaces().draw().image(asset.texture, box, style, 0.0F);
    }

    frame.surfaces().draw().stroke(box, theme::border.scaled_alpha(opacity),
                                   radius, theme::stroke);
}

void lobby_join_panel::draw_preview(core::game &game, join_state &view,
                                    const net::session &current,
                                    const rect &content, float opacity) {
    frame &frame = game.ui()->frame();

    const rect thumbnail{
        .x = content.x,
        .y = content.y,
        .w = join_thumbnail_size,
        .h = join_thumbnail_size,
    };

    lobby_join_panel::draw_thumbnail(game, current, thumbnail, opacity);

    const float info_height = static_cast<float>(preview_row_count) *
                              (top_gap + engine::ui::row_height);

    const rect info{
        .x = thumbnail.right() + join_thumbnail_gap,
        .y = thumbnail.y + ((join_thumbnail_size - info_height) * 0.5F),
        .w = content.w - join_thumbnail_size - join_thumbnail_gap,
        .h = info_height,
    };

    const std::string players_text =
        format_room_count(static_cast<unsigned>(current.room().people_count()),
                          static_cast<unsigned>(current.room().capacity));

    const std::array<std::string_view, preview_row_count> values = {
        current.room().room_name,
        current.room().map_name,
        players_text,
    };

    const std::array<std::string_view, preview_row_count> keys = {
        engine::i18n::key::roomName,
        engine::i18n::key::mapName,
        engine::i18n::key::labelPlayers,
    };

    for (int index = 0; index < preview_row_count; ++index) {
        const float top =
            info.y + top_gap +
            (static_cast<float>(index) * (top_gap + engine::ui::row_height));

        const row_boxes row = split_row(info, top);

        screen_helpers::field_label(frame, row.label,
                                    engine::i18n::tr(keys.at(index)), opacity);

        screen_helpers::label_elided(frame, row.control, values.at(index),
                                     theme::body_size,
                                     theme::body_text.scaled_alpha(opacity));
    }

    const lobby_join_panel::button_pair buttons =
        split_buttons(content, content.y + join_thumbnail_size + buttons_gap);

    engine::ui::button_style primary;
    primary.primary = true;
    primary.alpha = opacity;

    if (frame.buttons().button(widget_key("join-enter"), buttons.first,
                               engine::i18n::tr(engine::i18n::key::commonEnter),
                               primary)) {
        game.stop_server_browser();
        game.screens().set_screen(core::screen::RoleSelect);
    } else {
        engine::ui::button_style cancel_style;
        cancel_style.alpha = opacity;

        if (frame.buttons().button(
                widget_key("join-preview-cancel"), buttons.second,
                engine::i18n::tr(engine::i18n::key::commonCancel),
                cancel_style)) {
            view.leave_pending = true;
        }
    }
}

void lobby_join_panel::advance_join_view(core::game &game, frame &frame,
                                         join_state &view, int wanted) {
    if (game.session() == nullptr &&
        view.variant !=
            static_cast<int>(lobby_join_panel::join_variant::Form) &&
        !view.leave_pending) {
        lobby_join_panel::reset_join_view(view);
    }

    if (view.leave_pending) {
        view.fade.sync(false);
    } else {
        view.fade.sync(view.variant == wanted);
    }

    screen_helpers::advance_fade(frame, view.fade);

    if (view.leave_pending && !view.fade.visible()) {
        game.lobby_leave();
        game.lobby().state().message.at(0) = '\0';
        view.leave_pending = false;
        view.variant = static_cast<int>(lobby_join_panel::join_variant::Form);
        view.fade.reset();
        view.fade.sync(true);
        view.refreshed = false;
    } else if (!view.leave_pending && view.variant != wanted &&
               !view.fade.visible()) {
        view.variant = wanted;
        view.fade.reset();
        view.fade.sync(true);
    }
}

void lobby_join_panel::draw_joined_panel(core::game &game, join_state &view,
                                         frame &frame,
                                         lobby_join_panel::join_variant shown,
                                         float opacity) {
    const net::session *current = game.session();

    const rect panel =
        lobby_panel_box(frame, {
                                   .content_height = variant_height(shown),
                                   .padding = join_panel_padding,
                               });

    lobby_panel_helpers::draw_lobby_panel(frame, panel, opacity);

    const rect content = lobby_panel_content(panel, join_panel_padding);

    if (shown == lobby_join_panel::join_variant::Connecting) {
        lobby_join_panel::draw_connecting(frame, content, opacity);
    } else if (shown == lobby_join_panel::join_variant::Preview &&
               current != nullptr) {
        lobby_join_panel::draw_preview(game, view, *current, content, opacity);
    } else if (shown == lobby_join_panel::join_variant::Failed &&
               current != nullptr) {
        lobby_join_panel::draw_failed(game, view, *current, content, opacity);
    }
}

void lobby_join_panel::draw_server_dialogs(core::game &game, frame &frame,
                                           join_state &view) {
    if (view.add_modal.alive()) {
        game.lobby_ui().draw_server_add_dialog(frame, view.add_modal.current,
                                               !frame.focus().blocked() &&
                                                   view.add_modal.revealed());
    }

    if (view.delete_modal.alive()) {
        game.lobby_ui().draw_server_delete_dialog(
            frame, view.delete_modal.current,
            !frame.focus().blocked() && view.delete_modal.revealed());
    }
}
} // namespace manotete::game::ui
