#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/** Lives in `play_history_panel.cpp`, which owns the history panel's
    measurement and draw pass. */
void draw_history(core::state &game, frame_state &frame, play_state &state,
                  float opacity);

/** Draws a panel's empty state; the history panel calls it from another
    translation unit, so the body lives here. */
float draw_empty(frame_state &frame, const rect &body, std::string_view text,
                 float opacity);

namespace {
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float overlay_body_gap = 12.0f;

constexpr float empty_line_height = 28.0f;

constexpr float character_column_width = 160.0f;
constexpr float character_column_margin = 12.0f;
constexpr float character_row_margin = 16.0f;
constexpr float character_card_width = 162.0f;
constexpr float character_card_height = 242.0f;
constexpr float character_fit_width = 158.0f;
constexpr float character_fit_height = 238.0f;
constexpr float character_bar_height = 28.0f;
constexpr float character_nickname_height = 24.0f;

void draw_dim(frame_state &frame, float opacity) {
    if (opacity <= 0.0f) {
        return;
    }

    frame.draw->fill(frame.viewport, play_overlay_dim.scaled_alpha(opacity));
}

/** The body of one play panel; every panel receives the view it draws from. */
using panel_body = void (*)(core::state &, frame_state &, play_state &, float);

/** One fade-driven overlay of the play screen: the fade that carries its
    opacity and the flag that keeps it open, so the frame pass sets one target
    and advances one fade per row instead of repeating each pair. */
struct overlay_entry {
    fade *value;
    const bool *open;
};

/** A play panel drawn through `draw_panel`; the rows keep the order the panels
    stack in, which decides which one covers the others. */
struct panel_entry {
    const fade *value;
    bool *open;
    std::string_view title;
    panel_body body;
};

/** A play modal queued into `frame.popups` while it fades; the flag is copied
    as the frame queues it, so a modal opened by a panel that closes on the same
    frame still draws with that frame's interactivity. */
struct modal_entry {
    const fade *value;
    const bool *open;
    void (*draw)(core::state &, frame_state &, play_state &, bool);
};

void draw_panel(core::state &game, frame_state &frame, play_state &state,
                float opacity, bool &open, std::string_view title,
                panel_body body) {
    std::optional<input_block> guard;

    if (!open) {
        guard.emplace(frame);
    }

    draw_dim(frame, opacity);

    if (page_header(frame, title, true, opacity)) {
        open = false;

        if (!guard) {
            guard.emplace(frame);
        }
    }

    body(game, frame, state, opacity);
}

/** Draws the character card image of a player, asking the GPU for its size only
    when the card texture changed. */
void draw_portrait(core::state &game, frame_state &frame, play_state &state,
                   const play::player &player, const rect &content,
                   float opacity) {
    stage_image &image = state.portraits[player.info.id];
    const std::string &path = play::expression_path(player, 0);

    if (path.empty()) {
        image = {};
        return;
    }

    const engine::gpu::texture_id texture = game.assets->texture(path);

    if (texture == engine::gpu::texture_none) {
        image = {};
        return;
    }

    if (image.texture != texture) {
        const std::pair<int, int> size = game.gpu->texture_size(texture);

        image = {texture, static_cast<float>(size.first),
                 static_cast<float>(size.second)};
    }

    if (image.width <= 0.0f || image.height <= 0.0f) {
        return;
    }

    const float scale = std::min(character_fit_width / image.width,
                                 character_fit_height / image.height);

    const float width = std::max(1.0f, std::floor(image.width * scale));
    const float height = std::max(1.0f, std::floor(image.height * scale));

    const rect image_box{content.x + std::round((content.w - width) * 0.5f),
                         content.y + std::round((content.h - height) * 0.5f),
                         width, height};

    engine::ui::image_style picture;
    picture.tint = engine::ui::color{255, 255, 255, 255}.scaled_alpha(opacity);

    frame.draw->image(image.texture, image_box, picture, 0.0f);
}

void draw_characters(core::state &game, frame_state &frame, play_state &state,
                     float opacity) {
    const play::room &room = *core::active_play_room(game);
    const rect body = overlay_body(frame);

    const std::uint32_t count =
        static_cast<std::uint32_t>(std::ranges::count_if(
            room.players, [&room](const play::player &player) {
                return play_present_character(room, player);
            }));

    if (count == 0) {
        draw_empty(frame, body,
                   engine::i18n::tr(engine::i18n::key::playNoCharacters),
                   opacity);

        return;
    }

    const float pitch_x = character_column_width + character_column_margin;

    const int columns = std::max(
        1, static_cast<int>((body.w + character_column_margin) / pitch_x));

    const int row_count = (static_cast<int>(count) + columns - 1) / columns;

    const float pitch_y = character_card_height + character_nickname_height +
                          character_row_margin;

    const float content_height = static_cast<float>(row_count) * pitch_y;

    const widget_id scroll_id = widget_key("play-characters-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, content_height);

    std::size_t index = 0;

    for (const play::player &player : room.players) {
        if (!play_present_character(room, player)) {
            continue;
        }

        const int column = static_cast<int>(index) % columns;
        const int row = static_cast<int>(index) / columns;

        ++index;

        const float x = body.x + static_cast<float>(column) * pitch_x;
        const float y = body.y + static_cast<float>(row) * pitch_y - offset;

        if (y + character_card_height + character_nickname_height < body.y ||
            y > body.bottom()) {
            continue;
        }

        const corners radius =
            engine::ui::uniform_corners(engine::ui::theme::card_radius);

        const rect card{x, y, character_card_width, character_card_height};

        frame.draw->fill_rounded(
            card, engine::ui::theme::surface.scaled_alpha(opacity), radius);

        frame.draw->stroke(card,
                           engine::ui::theme::border.scaled_alpha(opacity),
                           radius, engine::ui::theme::stroke);

        const rect content{card.x + engine::ui::theme::stroke,
                           card.y + engine::ui::theme::stroke,
                           card.w - engine::ui::theme::stroke * 2.0f,
                           card.h - engine::ui::theme::stroke * 2.0f};

        draw_portrait(game, frame, state, player, content, opacity);

        const rect bar{content.x, content.bottom() - character_bar_height,
                       content.w, character_bar_height};

        const corners bar_radius{0.0f, 0.0f,
                                 engine::ui::theme::card_radius - 1.0f,
                                 engine::ui::theme::card_radius - 1.0f};

        frame.draw->fill_rounded(
            bar, engine::ui::theme::card_bar.scaled_alpha(opacity), bar_radius);

        frame.draw->fill(

            {content.x, bar.y - engine::ui::theme::stroke, content.w,
             engine::ui::theme::stroke},

            engine::ui::theme::card_bar_line.scaled_alpha(opacity));

        text_style name_style = engine::ui::make_text_style(
            static_cast<int>(engine::ui::theme::body_size),
            engine::ui::theme::body_text.scaled_alpha(opacity),
            text_align::Center, character_bar_height);

        name_style.ellipsis = true;

        frame.text->draw(*frame.draw, display_character_name(player), bar,
                         name_style);

        const rect nickname_body{card.x, card.y + character_card_height,
                                 character_column_width,
                                 character_nickname_height};

        text_style nickname_style = engine::ui::make_text_style(
            static_cast<int>(engine::ui::theme::small_size),
            engine::ui::theme::body_text.scaled_alpha(opacity),
            text_align::Center, character_nickname_height);

        nickname_style.ellipsis = true;

        frame.text->draw(*frame.draw, display_player_name(player),
                         nickname_body, nickname_style);
    }

    engine::ui::scroll_area_end(frame, scroll_id, body,
                                {content_height, offset}, opacity);
}
} // namespace

float draw_empty(frame_state &frame, const rect &body, std::string_view text,
                 float opacity) {
    label(frame, {body.x, body.y, body.w, empty_line_height}, text,

          static_cast<int>(engine::ui::theme::small_size),
          engine::ui::theme::secondary.scaled_alpha(opacity), text_align::Left);

    return body.y + empty_line_height;
}

std::string_view display_character_name(const play::player &player) {
    if (player.info.observer != 0) {
        return engine::i18n::tr(engine::i18n::key::roleObserver);
    }

    if (player.info.in_game == 0) {
        return engine::i18n::tr(engine::i18n::key::characterNone);
    }

    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return net::wire_text(player.info.character_name, net::name_capacity);
}

std::string_view display_player_name(const play::player &player) {
    if (play_room_role(player)) {
        return engine::i18n::tr(engine::i18n::key::roleUnclaimed);
    }

    return net::wire_text(player.info.nickname, net::name_capacity);
}

rect overlay_body(const frame_state &frame) {
    const rect area = page_area(frame);

    return {area.x, area.y + header_height + overlay_body_gap, area.w,
            area.h - header_height - overlay_body_gap};
}

void draw_play_panels(core::state &game, frame_state &frame,
                      play_state &state) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    play::room &room = *core::active_play_room(game);

    if (!state.admin_open) {
        state.admin_modal_open = false;
        state.kick_modal_open = false;
        state.broadcast_modal_open = false;
        state.broadcast_text.clear();

        /** A playback keeps the play-script window open without the admin panel
            behind it, so its Stop control stays reachable. */
        if (!room.script.active) {
            state.script_open = false;
            state.script_add_open = false;
            state.script_delete_open = false;
            state.script_dropdown_open = false;
            state.script_teleport_dropdown_open = false;
        }
    }

    if (!room.admin_logged) {
        state.kick_modal_open = false;
        state.broadcast_modal_open = false;
        state.broadcast_text.clear();
        state.script_open = false;
        state.script_add_open = false;
        state.script_delete_open = false;
        state.script_dropdown_open = false;
        state.script_teleport_dropdown_open = false;
    }

    const bool login_open = state.admin_modal_open && state.admin_open;

    const bool kick_open =
        state.kick_modal_open && state.admin_open && room.admin_logged;

    const bool broadcast_open =
        state.broadcast_modal_open && state.admin_open && room.admin_logged;

    const bool bots_open = state.bots_open && state.admin_open;

    const bool bots_add_open = state.bots_add_open && state.admin_open;

    const bool script_open = state.script_open && room.admin_logged &&
                             (state.admin_open || room.script.active);

    const bool script_add_open = state.script_add_open && script_open;

    const bool script_delete_open = state.script_delete_open && script_open;

    const bool login_was_open = state.login_was_open;

    const std::array<overlay_entry, 12> overlays = {
        {{&state.history, &state.history_open},
         {&state.characters, &state.characters_open},
         {&state.server, &state.server_open},
         {&state.admin, &state.admin_open},
         {&state.admin_login, &login_open},
         {&state.kick, &kick_open},
         {&state.broadcast, &broadcast_open},
         {&state.bots, &bots_open},
         {&state.bots_add, &bots_add_open},
         {&state.script, &script_open},
         {&state.script_add, &script_add_open},
         {&state.script_delete, &script_delete_open}}};

    for (const overlay_entry &entry : overlays) {
        entry.value->target = *entry.open ? 1.0f : 0.0f;
    }

    for (const overlay_entry &entry : overlays) {
        advance_fade(frame, *entry.value);
    }

    const std::array<panel_entry, 3> panels = {
        {{&state.history, &state.history_open,
          engine::i18n::key::playButtonHistory, draw_history},

         {&state.characters, &state.characters_open,
          engine::i18n::key::playButtonCharacters, draw_characters},

         {&state.server, &state.server_open,
          engine::i18n::key::playButtonServer, draw_server}}};

    for (const panel_entry &entry : panels) {
        if (entry.value->current <= 0.0f) {
            continue;
        }

        draw_panel(game, frame, state, entry.value->current, *entry.open,
                   engine::i18n::tr(entry.title), entry.body);
    }

    if (state.admin.current > 0.0f) {
        std::optional<input_block> modal_guard;

        if (login_open || kick_open || broadcast_open || bots_open ||
            bots_add_open || state.script.current > 0.0f) {
            modal_guard.emplace(frame);
        }

        draw_panel(game, frame, state, state.admin.current, state.admin_open,
                   engine::i18n::tr(engine::i18n::key::adminPanel), draw_admin);

        if (!state.admin_open) {
            state.admin_modal_open = false;
            state.kick_modal_open = false;
            state.broadcast_modal_open = false;
            state.bots_open = false;
            state.bots_add_open = false;
        }
    }

    if (state.admin_login.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, login_open,
                                focus = login_open && !login_was_open] {
            draw_login_modal(game, frame, state, login_open, focus);
        });
    }

    const std::array<modal_entry, 7> modals = {
        {{&state.kick, &kick_open, draw_kick_modal},

         {&state.broadcast, &broadcast_open, draw_broadcast_modal},

         {&state.bots, &bots_open, draw_bots_window},

         {&state.bots_add, &bots_add_open, draw_bots_add_window},

         {&state.script, &script_open, draw_play_script_window},

         {&state.script_add, &script_add_open, draw_script_add_modal},

         {&state.script_delete, &script_delete_open,
          draw_script_delete_modal}}};

    for (const modal_entry &entry : modals) {
        if (entry.value->current <= 0.0f) {
            continue;
        }

        const bool modal_open = *entry.open;

        frame.popups.push_back(
            [&game, &frame, &state, paint = entry.draw, modal_open] {
                paint(game, frame, state, modal_open);
            });
    }

    if (login_was_open && !login_open) {
        state.admin_password.clear();
    }

    state.login_was_open = login_open;
}
} // namespace manotete::game::ui
