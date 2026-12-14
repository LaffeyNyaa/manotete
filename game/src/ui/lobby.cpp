#include "manotete/game/net/lobby.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_dialogs.h"
#include "manotete/game/ui/lobby_list.h"
#include "manotete/game/ui/lobby_panel.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;

namespace theme = engine::ui::theme;

constexpr float panel_padding = 20.0f;
constexpr float top_gap = 12.0f;
constexpr float buttons_gap = 16.0f;
constexpr float button_gap = 10.0f;
constexpr float button_height = 40.0f;
constexpr float status_padding = 16.0f;
constexpr float line_height = 22.0f;
constexpr float thumbnail_size = 200.0f;
constexpr float thumbnail_gap = 20.0f;
constexpr float thumbnail_radius = 10.0f;
constexpr int preview_row_count = 3;

/** The join screen shows the server list or a panel over a pending session. */
enum class join_variant : std::uint8_t {
    Form = 0,
    Connecting,
    Preview,
    Failed,
};

/** Falls a stale join view back to the list. The view outlives the session,
    because the screen keeps drawing its panel through the fade out and the
    session is released only once the cover reaches the next screen; a preview
    or failed panel left behind would otherwise read a session that is gone. */
void reset_join_view(join_state &view) {
    view.variant = static_cast<int>(join_variant::Form);
    view.fade.current = 1.0f;
    view.fade.target = 1.0f;
    view.leave_pending = false;
    view.refreshed = false;
    view.click_timer = 0.0f;
    view.click_index = static_cast<std::size_t>(-1);
}

join_variant desired_variant(const core::state &game) {
    const net::session *current = game.session.get();

    if (current == nullptr) {
        return join_variant::Form;
    }

    switch (current->current_stage) {
    case net::stage::Preview:
        return join_variant::Preview;

    case net::stage::Closed:
        return join_variant::Failed;

    default:
        return join_variant::Connecting;
    }
}

/** The height the content of a join variant needs, panel padding excluded. */
float variant_height(join_variant variant) {
    if (variant == join_variant::Connecting) {
        return (status_padding * 2.0f) + line_height;
    }

    if (variant == join_variant::Failed) {
        return (status_padding * 2.0f) + line_height + buttons_gap +
               button_height;
    }

    if (variant == join_variant::Preview) {
        return thumbnail_size + buttons_gap + button_height;
    }

    return 0.0f;
}

struct button_pair {
    rect first;
    rect second;
};

button_pair split_buttons(const rect &content, float top) {
    const float width = (content.w - button_gap) * 0.5f;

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

void draw_connecting(frame_state &frame, const rect &content, float opacity) {
    label(frame,
          {
              .x = content.x,
              .y = content.y + status_padding,
              .w = content.w,
              .h = line_height,
          },
          engine::i18n::tr(engine::i18n::key::netConnecting), theme::body_size,
          theme::secondary.scaled_alpha(opacity), text_align::Center);
}

void draw_failed(core::state &game, join_state &view,
                 const net::session &current, const rect &content,
                 float opacity) {
    frame_state &frame = game.ui->frame();

    const std::string_view text =
        current.error.empty()
            ? engine::i18n::tr(engine::i18n::key::netConnectionFailed)
            : std::string_view(current.error_text());

    label_elided(frame,
                 {
                     .x = content.x,
                     .y = content.y + status_padding,
                     .w = content.w,
                     .h = line_height,
                 },
                 text, theme::body_size, theme::error.scaled_alpha(opacity),
                 text_align::Center);

    const float top =
        content.y + (status_padding * 2.0f) + line_height + buttons_gap;

    engine::ui::button_style back_style;
    back_style.alpha = opacity;

    if (engine::ui::button(
            frame, widget_key("join-failed-back"),
            {.x = content.x, .y = top, .w = content.w, .h = button_height},
            engine::i18n::tr(engine::i18n::key::commonBack), back_style)) {
        view.leave_pending = true;
    }
}

/** The thumbnail the room offers, empty until its texture is uploaded. */
image preview_thumbnail(core::state &game, const net::session &current) {
    image result;

    if (current.thumbnail_path.empty()) {
        return result;
    }

    result.texture = game.assets->texture(current.thumbnail_path);

    if (result.texture == engine::gpu::texture_none) {
        return result;
    }

    const std::pair<int, int> size = game.gpu->texture_size(result.texture);
    result.width = size.first;
    result.height = size.second;

    return result;
}

void draw_thumbnail(core::state &game, const net::session &current,
                    const rect &box, float opacity) {
    frame_state &frame = game.ui->frame();

    const engine::ui::corners radius =
        engine::ui::uniform_corners(thumbnail_radius);

    frame.draw->fill_rounded(box, theme::control.scaled_alpha(opacity), radius);

    const image asset = preview_thumbnail(game, current);

    if (asset.texture == engine::gpu::texture_none) {
        label(frame, box, engine::i18n::tr(engine::i18n::key::loadingTitle),
              theme::body_size, theme::secondary.scaled_alpha(opacity),
              text_align::Center);
    } else {
        engine::ui::image_style style;
        style.radius = radius;
        style.cover = false;

        style.tint = engine::ui::color{.r = 255, .g = 255, .b = 255, .a = 255}
                         .scaled_alpha(opacity);

        frame.draw->image(asset.texture, box, style, 0.0f);
    }

    frame.draw->stroke(box, theme::border.scaled_alpha(opacity), radius,
                       theme::stroke);
}

void draw_preview(core::state &game, join_state &view,
                  const net::session &current, const rect &content,
                  float opacity) {
    frame_state &frame = game.ui->frame();

    const rect thumbnail{
        .x = content.x,
        .y = content.y,
        .w = thumbnail_size,
        .h = thumbnail_size,
    };

    draw_thumbnail(game, current, thumbnail, opacity);

    const float info_height = static_cast<float>(preview_row_count) *
                              (top_gap + engine::ui::row_height);

    const rect info{
        .x = thumbnail.right() + thumbnail_gap,
        .y = thumbnail.y + ((thumbnail_size - info_height) * 0.5f),
        .w = content.w - thumbnail_size - thumbnail_gap,
        .h = info_height,
    };

    const std::string players_text =
        format_room_count(static_cast<unsigned>(current.people_count()),
                          static_cast<unsigned>(current.capacity));

    const std::array<std::string_view, preview_row_count> values = {
        current.room_name,
        current.map_name,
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

        field_label(frame, row.label, engine::i18n::tr(keys.at(index)),
                    opacity);

        label_elided(frame, row.control, values.at(index), theme::body_size,
                     theme::body_text.scaled_alpha(opacity));
    }

    const button_pair buttons =
        split_buttons(content, content.y + thumbnail_size + buttons_gap);

    engine::ui::button_style primary;
    primary.primary = true;
    primary.alpha = opacity;

    if (engine::ui::button(frame, widget_key("join-enter"), buttons.first,
                           engine::i18n::tr(engine::i18n::key::commonEnter),
                           primary)) {
        net::stop_server_browser(game);
        core::set_screen(game, core::screen::RoleSelect);
    } else {
        engine::ui::button_style cancel_style;
        cancel_style.alpha = opacity;

        if (engine::ui::button(
                frame, widget_key("join-preview-cancel"), buttons.second,
                engine::i18n::tr(engine::i18n::key::commonCancel),
                cancel_style)) {
            view.leave_pending = true;
        }
    }
}

/** Keeps the join panel faded with the desired variant, switching views only
    between frames where it is fully transparent. */
void advance_join_view(core::state &game, frame_state &frame, join_state &view,
                       int wanted) {
    if (game.session == nullptr &&
        view.variant != static_cast<int>(join_variant::Form) &&
        !view.leave_pending) {
        reset_join_view(view);
    }

    if (view.leave_pending) {
        view.fade.target = 0.0f;
    } else {
        view.fade.target = view.variant == wanted ? 1.0f : 0.0f;
    }

    advance_fade(frame, view.fade);

    if (view.leave_pending && view.fade.current <= 0.0f) {
        net::lobby_leave(game);
        game.lobby.message.at(0) = '\0';
        view.leave_pending = false;
        view.variant = static_cast<int>(join_variant::Form);
        view.fade.current = 0.0f;
        view.fade.target = 1.0f;
        view.refreshed = false;
    } else if (!view.leave_pending && view.variant != wanted &&
               view.fade.current <= 0.0f) {
        view.variant = wanted;
        view.fade.current = 0.0f;
        view.fade.target = 1.0f;
    }
}

/** The pending-session panel: connecting, the room preview or the failure. */
void draw_joined_panel(core::state &game, join_state &view, frame_state &frame,
                       join_variant shown, float opacity) {
    const net::session *current = game.session.get();

    const rect panel =
        lobby_panel_box(frame, {
                                   .content_height = variant_height(shown),
                                   .padding = panel_padding,
                               });

    draw_lobby_panel(frame, panel, opacity);

    const rect content = lobby_panel_content(panel, panel_padding);

    if (shown == join_variant::Connecting) {
        draw_connecting(frame, content, opacity);
    } else if (shown == join_variant::Preview && current != nullptr) {
        draw_preview(game, view, *current, content, opacity);
    } else if (shown == join_variant::Failed && current != nullptr) {
        draw_failed(game, view, *current, content, opacity);
    }
}

/** The saved-server add and delete dialogs with their interactive windows. */
void draw_server_dialogs(core::state &game, frame_state &frame,
                         join_state &view) {
    if (view.add_modal.target > 0.0f || view.add_modal.current > 0.0f) {
        draw_server_add_dialog(game, frame, view.add_modal.current,
                               !frame.blocked && view.add_modal.target > 0.0f &&
                                   view.add_modal.current >= 1.0f);
    }

    if (view.delete_modal.target > 0.0f || view.delete_modal.current > 0.0f) {
        draw_server_delete_dialog(game, frame, view.delete_modal.current,
                                  !frame.blocked &&
                                      view.delete_modal.target > 0.0f &&
                                      view.delete_modal.current >= 1.0f);
    }
}
} // namespace

void draw_join(core::state &game) {
    frame_state &frame = game.ui->frame();

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (game.join_view == nullptr) {
        game.join_view = std::make_unique<join_state>();
    }

    join_state &view = *game.join_view;

    const bool dialog_open = server_dialogs_open(view);

    if (!dialog_open && !view.leave_pending && escape_pressed(frame)) {
        core::set_screen(game, core::screen::Menu);
    }

    std::optional<input_block> header_guard;

    if (dialog_open) {
        header_guard.emplace(frame);
    }

    if (page_header(frame, engine::i18n::tr(engine::i18n::key::menuJoinGame),
                    !view.leave_pending)) {
        core::set_screen(game, core::screen::Menu);
    }

    header_guard.reset();

    const int wanted = static_cast<int>(desired_variant(game));

    advance_join_view(game, frame, view, wanted);

    const auto shown = static_cast<join_variant>(view.variant);
    const float opacity = std::clamp(view.fade.current, 0.0f, 1.0f);

    const bool ready = !dialog_open && !view.leave_pending &&
                       view.variant == wanted && view.fade.current >= 1.0f;

    if (shown == join_variant::Form && !view.refreshed) {
        view.refreshed = true;
        net::refresh_saved_servers(game);
    }

    {
        std::optional<input_block> guard;

        if (!ready) {
            guard.emplace(frame);
        }

        if (shown == join_variant::Form) {
            draw_server_list(game, opacity, ready);
        } else {
            draw_joined_panel(game, view, frame, shown, opacity);
        }
    }

    draw_server_dialogs(game, frame, view);

    advance_fade(frame, view.add_modal);
    advance_fade(frame, view.delete_modal);
}
} // namespace manotete::game::ui
