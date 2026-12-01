#include "mano/game/ui/screens.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/net/lobby.h"
#include "mano/game/net/session.h"
#include "mano/game/play/rules.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui {

namespace {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;

namespace theme = engine::ui::theme;

constexpr float panel_width = 640.0f;
constexpr float panel_padding = 20.0f;
constexpr float panel_radius = 12.0f;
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
constexpr float loading_padding = 24.0f;
constexpr float loading_title_line = 29.0f;
constexpr float track_gap = 18.0f;
constexpr float track_height = 24.0f;
constexpr float detail_gap = 12.0f;
constexpr float closed_button_gap = 20.0f;
constexpr float closed_button_width = 200.0f;
constexpr int loading_title_size = 24;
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

/** The area the centered panels of the join and loading screens sit in. */
rect center_area(const frame_state &frame) {
    const rect body = page_area(frame);

    return {body.x, body.y + header_height, body.w, body.h - header_height};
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

rect centered_panel(const frame_state &frame, float content_height) {
    const rect center = center_area(frame);
    const float inset = panel_padding + theme::stroke;
    const float height = content_height + inset * 2.0f;

    return {center.x + (center.w - panel_width) * 0.5f,
            center.y + (center.h - height) * 0.5f, panel_width, height};
}

void draw_panel(frame_state &frame, const rect &panel, float opacity) {
    const engine::ui::corners radius{panel_radius};

    frame.draw->fill_rounded(
        panel, engine::ui::rgb(0x17171E, 0xF5).scaled_alpha(opacity), radius);

    frame.draw->stroke(panel, theme::border_strong.scaled_alpha(opacity),
                       radius, theme::stroke);
}

/** The area inside a panel border and padding. */
rect panel_content(const rect &panel) {
    const float inset = panel_padding + theme::stroke;

    return {panel.x + inset, panel.y + inset, panel.w - inset * 2.0f,
            panel.h - inset * 2.0f};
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

    text_field(frame, widget_key("join-address"), row.control,
               game.lobby.join_address, game.lobby.join_address.size() - 1,
               opacity);

    float bottom = row.control.bottom();

    if (game.lobby.message[0] != '\0') {
        label(frame, {content.x, bottom + message_gap, content.w, line_height},

              game.lobby.message.data(), 18, theme::error.scaled_alpha(opacity),
              text_align::Center);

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

    if (connect || (enter_pressed(frame) && frame.focus_id != 0)) {
        net::start_join(game);
    } else if (cancel) {
        core::set_screen(game, core::screen::Menu);
    }
}

void draw_connecting(frame_state &frame, const rect &content, float opacity) {
    label(frame,
          {content.x, content.y + status_padding, content.w, line_height},

          engine::i18n::tr(engine::i18n::key::netConnecting), 18,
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

          18, theme::error.scaled_alpha(opacity), text_align::Center);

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
        label(frame, box, engine::i18n::tr(engine::i18n::key::loadingTitle), 18,
              theme::secondary.scaled_alpha(opacity), text_align::Center);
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

    SDL_snprintf(players_text, sizeof(players_text), "%u/%u",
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

        label(frame, row.control, values[index], 18,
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

void draw_progress(frame_state &frame, const net::session &current) {
    const float title_height =
        current.loading_title.empty() ? 0.0f : loading_title_line;

    const float detail_height =
        current.loading_detail.empty() ? 0.0f : line_height;

    const float error_height =
        current.loading_error.empty() ? 0.0f : line_height * 2.0f;

    const float inset = loading_padding + theme::stroke;

    const float height = inset * 2.0f + title_height + track_gap +
                         track_height + detail_gap + detail_height +
                         error_height;

    const rect center = center_area(frame);

    const rect panel{center.x + (center.w - panel_width) * 0.5f,
                     center.y + (center.h - height) * 0.5f, panel_width,
                     height};

    draw_panel(frame, panel, 1.0f);

    const rect content = panel_content(panel);
    float top = content.y;

    if (title_height > 0.0f) {
        engine::ui::text_style style;
        style.size = loading_title_size;
        style.face = engine::ui::font_face::Title;
        style.tint = theme::body_text;
        style.align = text_align::Center;
        style.line_height = title_height;

        frame.text->draw(*frame.draw, current.loading_title,
                         {content.x, top, content.w, title_height}, style);

        top += title_height;
    }

    top += track_gap;

    engine::ui::progress_bar(frame, {content.x, top, content.w, track_height},
                             current.progress_shown);

    top += track_height + detail_gap;

    if (detail_height > 0.0f) {
        label(frame, {content.x, top, content.w, detail_height},
              current.loading_detail, 18, theme::secondary, text_align::Center);

        top += detail_height;
    }

    if (error_height > 0.0f) {
        engine::ui::text_style style;
        style.size = 18;
        style.tint = theme::error;
        style.align = text_align::Center;
        style.wrap = true;
        style.line_height = line_height;

        frame.text->draw(*frame.draw, current.loading_error,
                         {content.x, top, content.w, error_height}, style);
    }
}

void draw_closed(core::state &game, const net::session &current) {
    frame_state &frame = game.ui->frame();

    const std::string_view text =
        current.error.empty()
            ? engine::i18n::tr(engine::i18n::key::netDisconnected)
            : std::string_view(current.error_text());

    const std::string_view back =
        engine::i18n::tr(engine::i18n::key::commonBackToMenu);

    const float width =
        std::max(closed_button_width, button_width(frame, back));

    const rect center = center_area(frame);
    const float height = line_height + closed_button_gap + button_height;
    const float top = center.y + (center.h - height) * 0.5f;

    label(frame, {center.x, top, center.w, line_height}, text, 18, theme::error,
          text_align::Center);

    const rect box{center.x + (center.w - width) * 0.5f,
                   top + line_height + closed_button_gap, width, button_height};

    if (engine::ui::button(frame, widget_key("loading-back"), box, back)) {
        core::set_screen(game, core::screen::Menu);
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

    const rect panel = centered_panel(frame, variant_height(game, shown));
    draw_panel(frame, panel, opacity);

    const rect content = panel_content(panel);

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

void draw_loading(core::state &game) {
    frame_state &frame = game.ui->frame();
    net::session *current = game.session.get();
    bool leaving = false;

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (current == nullptr) {
        core::set_screen(game, core::screen::Menu);

        return;
    }

    if (current->current_stage == net::stage::Playing) {
        play::reset(game);
        core::set_screen(game, core::screen::PlayState);
        leaving = true;
    } else if (current->current_stage == net::stage::Preview &&
               !current->claim_requested && !game.transition_pending) {
        core::set_screen(game, core::screen::RoleSelect);
        leaving = true;
    }

    if (leaving) {
        frame.interactive = false;
    }

    if (page_header(frame, engine::i18n::tr(engine::i18n::key::loadingTitle)) &&
        !leaving) {
        core::set_screen(game, core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        core::set_screen(game, core::screen::Menu);
    }

    if (current->current_stage == net::stage::Closed) {
        draw_closed(game, *current);

        return;
    }

    draw_progress(frame, *current);
}

} // namespace mano::game::ui
