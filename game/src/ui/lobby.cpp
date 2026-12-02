#include "mano/game/ui/screens.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/net/lobby.h"
#include "mano/game/net/session.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/lobby_panel.h"
#include "mano/game/ui/room_count.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui {

namespace {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;

namespace theme = engine::ui::theme;

constexpr float panel_padding = 20.0f;
constexpr float top_gap = 12.0f;
constexpr float message_gap = 10.0f;
constexpr float buttons_gap = 16.0f;
constexpr float button_gap = 10.0f;
constexpr float button_height = 40.0f;
constexpr float status_padding = 16.0f;
constexpr float line_height = 22.0f;
constexpr float thumbnail_size = 200.0f;
constexpr float thumbnail_gap = 20.0f;
constexpr float thumbnail_radius = 10.0f;
constexpr int preview_row_count = 3;

/** The join screen shows one of four panels. */
enum class join_variant { Form = 0, Connecting, Preview, Failed };

/** Falls a stale join view back to the form. The view outlives the session,
    because the screen keeps drawing its panel through the fade out and the
    session is released only once the cover reaches the next screen; a preview
    or failed panel left behind would otherwise read a session that is gone. */
void reset_join_view(join_state &view) {
    view.variant = static_cast<int>(join_variant::Form);
    view.fade.current = 1.0f;
    view.fade.target = 1.0f;
    view.focus_pending = true;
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
float variant_height(const core::state &game, join_variant variant) {
    switch (variant) {
    case join_variant::Connecting:
        return status_padding * 2.0f + line_height;

    case join_variant::Failed:
        return status_padding * 2.0f + line_height + buttons_gap +
               button_height;

    case join_variant::Preview:
        return thumbnail_size + buttons_gap + button_height;

    default: {
        float height =
            top_gap + engine::ui::row_height + buttons_gap + button_height;

        if (game.lobby.message[0] != '\0') {
            height += message_gap + line_height;
        }

        return height;
    }
    }
}

struct button_pair {
    rect first;
    rect second;
};

button_pair split_buttons(const rect &content, float top) {
    const float width = (content.w - button_gap) * 0.5f;

    return {{content.x, top, width, button_height},
            {content.x + width + button_gap, top, width, button_height}};
}

void draw_form(core::state &game, const rect &content, float opacity) {
    frame_state &frame = game.ui->frame();

    const row_boxes row = split_row(content, content.y + top_gap);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::labelAddress), opacity);

    const engine::ui::text_input_result typed = text_field(
        frame, widget_key("join-address"), row.control, game.lobby.join_address,
        game.lobby.join_address.size() - 1, opacity);

    float bottom = row.control.bottom();

    if (game.lobby.message[0] != '\0') {
        label(frame, {content.x, bottom + message_gap, content.w, line_height},

              game.lobby.message.data(), theme::body_size,
              theme::error.scaled_alpha(opacity), text_align::Center);

        bottom += message_gap + line_height;
    }

    const button_pair buttons = split_buttons(content, bottom + buttons_gap);

    engine::ui::button_style primary;
    primary.primary = true;
    primary.alpha = opacity;

    const bool connect = engine::ui::button(
        frame, widget_key("join-connect"), buttons.first,
        engine::i18n::tr(engine::i18n::key::commonOk), primary);

    engine::ui::button_style cancel_style;
    cancel_style.alpha = opacity;

    const bool cancel = engine::ui::button(
        frame, widget_key("join-cancel"), buttons.second,
        engine::i18n::tr(engine::i18n::key::commonCancel), cancel_style);

    if (connect || typed.submitted) {
        net::start_join(game);
    } else if (cancel) {
        core::set_screen(game, core::screen::Menu);
    }
}

void draw_connecting(frame_state &frame, const rect &content, float opacity) {
    label(frame,
          {content.x, content.y + status_padding, content.w, line_height},

          engine::i18n::tr(engine::i18n::key::netConnecting), theme::body_size,
          theme::secondary.scaled_alpha(opacity), text_align::Center);
}

void draw_failed(core::state &game, const net::session &current,
                 const rect &content, float opacity) {
    frame_state &frame = game.ui->frame();

    const std::string_view text =
        current.error.empty()
            ? engine::i18n::tr(engine::i18n::key::netConnectionFailed)
            : std::string_view(current.error_text());

    label(frame,
          {content.x, content.y + status_padding, content.w, line_height}, text,

          theme::body_size, theme::error.scaled_alpha(opacity),
          text_align::Center);

    const float top =
        content.y + status_padding * 2.0f + line_height + buttons_gap;

    engine::ui::button_style back_style;
    back_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("join-failed-back"),
                           {content.x, top, content.w, button_height},

                           engine::i18n::tr(engine::i18n::key::commonBack),
                           back_style)) {
        core::set_screen(game, core::screen::Menu);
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
    const engine::ui::corners radius{thumbnail_radius};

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

        style.tint =
            engine::ui::color{255, 255, 255, 255}.scaled_alpha(opacity);

        frame.draw->image(asset.texture, box, style, 0.0f);
    }

    frame.draw->stroke(box, theme::border.scaled_alpha(opacity), radius,
                       theme::stroke);
}

void draw_preview(core::state &game, const net::session &current,
                  const rect &content, float opacity) {
    frame_state &frame = game.ui->frame();

    const rect thumbnail{content.x, content.y, thumbnail_size, thumbnail_size};
    draw_thumbnail(game, current, thumbnail, opacity);

    const float info_height = static_cast<float>(preview_row_count) *
                              (top_gap + engine::ui::row_height);

    const rect info{thumbnail.right() + thumbnail_gap,
                    thumbnail.y + (thumbnail_size - info_height) * 0.5f,
                    content.w - thumbnail_size - thumbnail_gap, info_height};

    char players_text[32] = {};

    format_room_count(players_text, sizeof(players_text),
                      static_cast<unsigned>(current.people_count()),
                      static_cast<unsigned>(current.capacity));

    const std::string_view values[preview_row_count] = {
        current.room_name, current.map_name, players_text};

    const std::string_view keys[preview_row_count] = {
        engine::i18n::key::roomName, engine::i18n::key::mapName,
        engine::i18n::key::labelPlayers};

    for (int index = 0; index < preview_row_count; ++index) {
        const float top =
            info.y + top_gap +
            static_cast<float>(index) * (top_gap + engine::ui::row_height);

        const row_boxes row = split_row(info, top);

        field_label(frame, row.label, engine::i18n::tr(keys[index]), opacity);

        label(frame, row.control, values[index], theme::body_size,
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
        core::set_screen(game, core::screen::RoleSelect);
    } else {
        engine::ui::button_style cancel_style;
        cancel_style.alpha = opacity;

        if (engine::ui::button(
                frame, widget_key("join-preview-cancel"), buttons.second,
                engine::i18n::tr(engine::i18n::key::commonCancel),
                cancel_style)) {
            core::set_screen(game, core::screen::Menu);
        }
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

    if (page_header(frame, engine::i18n::tr(engine::i18n::key::menuJoinGame))) {
        core::set_screen(game, core::screen::Menu);
    }

    if (escape_pressed(frame)) {
        core::set_screen(game, core::screen::Menu);
    }

    const int wanted = static_cast<int>(desired_variant(game));

    if (game.session == nullptr &&
        view.variant != static_cast<int>(join_variant::Form)) {
        reset_join_view(view);
    }

    view.fade.target = view.variant == wanted ? 1.0f : 0.0f;
    advance_fade(frame, view.fade);

    if (view.variant != wanted && view.fade.current <= 0.0f) {
        view.variant = wanted;
        view.fade.current = 0.0f;
        view.fade.target = 1.0f;
    }

    const join_variant shown = static_cast<join_variant>(view.variant);
    const float opacity = std::clamp(view.fade.current, 0.0f, 1.0f);
    const bool ready = view.variant == wanted && view.fade.current >= 1.0f;

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    if (view.focus_pending && ready && shown == join_variant::Form) {
        frame.focus_id = widget_key("join-address");
        view.focus_pending = false;
    }

    const rect panel =
        lobby_panel_box(frame, variant_height(game, shown), panel_padding);

    draw_lobby_panel(frame, panel, opacity);

    const rect content = lobby_panel_content(panel, panel_padding);

    const net::session *current = game.session.get();

    switch (shown) {
    case join_variant::Connecting:
        draw_connecting(frame, content, opacity);
        break;

    case join_variant::Preview:
        if (current != nullptr) {
            draw_preview(game, *current, content, opacity);
        }

        break;

    case join_variant::Failed:
        if (current != nullptr) {
            draw_failed(game, *current, content, opacity);
        }

        break;

    default:
        draw_form(game, content, opacity);
        break;
    }
}

} // namespace mano::game::ui
