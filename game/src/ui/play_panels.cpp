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
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::text_align;
using engine::ui::text_style;
constexpr float overlay_body_gap = 12.0F;
constexpr float empty_line_height = 28.0F;
constexpr float character_column_width = 160.0F;
constexpr float character_column_margin = 12.0F;
constexpr float character_row_margin = 16.0F;
constexpr float character_card_height = 242.0F;
constexpr float character_fit_width = 158.0F;
constexpr float character_fit_height = 238.0F;
constexpr float character_bar_height = 28.0F;
constexpr float character_nickname_height = 24.0F;

/// How many cards of `character_column_width` fit across `available`, never
/// fewer than one column.
/// @param available Scalar value in available, in the units of the surrounding
/// layout.
/// @return Computed count or index.
int character_columns(float available) {
    const float pitch_x = character_column_width + character_column_margin;

    return std::max(
        1, static_cast<int>((available + character_column_margin) / pitch_x));
}

/// Frame-drawing and state-mutating helpers for the play panels module.
struct play_panels_local {
    static void draw_dim(frame &frame, float opacity);
};

void play_panels_local::draw_dim(frame &frame, float opacity) {
    if (opacity <= 0.0F) {
        return;
    }

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 play_overlay_dim.scaled_alpha(opacity));
}

/// The body of one play panel; every panel receives the view it draws from.
using modal_draw = void (play_view::*)(core::game &, frame &, bool);

/// One fade-driven overlay of the play screen: the fade that carries its
/// opacity and the flag that keeps it open, so the frame pass sets one target
/// and advances one fade per row instead of repeating each pair.
struct overlay_entry {
    fade *value;
    const bool *open;
};

/// A play panel drawn through `draw_panel`; the rows keep the order the panels
/// stack in, which decides which one covers the others.
struct panel_entry {
    const fade *value;
    bool *open;
    std::string_view title;
    panel_body body;
};

/// A play modal queued into `frame.popups` while it fades; the flag is copied
/// as the frame queues it, so a modal opened by a panel that closes on the same
/// frame still draws with that frame's interactivity.
struct modal_entry {
    const fade *value;
    const bool *open;
    modal_draw draw;
};
} // namespace

/// Draws a panel's empty state; the history panel calls it from another
/// translation unit, so the body lives here.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param body Inner body rectangle in logical pixels.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @return Computed value in the units of the surrounding layout.
float play_shared_helpers::draw_empty(frame &frame, const rect &body,
                                      std::string_view text, float opacity) {
    screen_helpers::label(
        frame, {.x = body.x, .y = body.y, .w = body.w, .h = empty_line_height},
        text, static_cast<int>(engine::ui::theme::small_size),
        engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left);

    return body.y + empty_line_height;
}

std::string_view display_character_name(const play::player &player) {
    if (play_observer_role(player)) {
        return engine::i18n::tr(engine::i18n::key::roleObserver);
    }

    if (player.info.in_game == 0) {
        return engine::i18n::tr(engine::i18n::key::characterNone);
    }

    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return net::wire_text(player.info.character_name);
}

std::string_view display_player_name(const play::player &player) {
    if (play_room_role(player)) {
        return engine::i18n::tr(engine::i18n::key::roleUnclaimed);
    }

    return net::wire_text(player.info.nickname);
}

rect overlay_body(const frame &frame) {
    const rect area = page_area(frame);

    return {
        .x = area.x,
        .y = area.y + header_height + overlay_body_gap,
        .w = area.w,
        .h = area.h - header_height - overlay_body_gap,
    };
}

void play_view::draw_panel(core::game &game, frame &frame, float opacity,
                           bool &open, std::string_view title,
                           panel_body body) {
    play_view &state = *this;
    std::optional<input_block> guard;

    if (!open) {
        guard.emplace(frame);
    }

    play_panels_local::draw_dim(frame, opacity);

    if (screen_helpers::page_header(frame, title, true, opacity)) {
        open = false;

        if (!guard) {
            guard.emplace(frame);
        }
    }

    (state.*body)(game, frame, opacity);
}

/// Draws the character card image of a player, asking the GPU for its size only
/// when the card texture changed.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param player Player whose identity and permissions are checked.
/// @param content Inner content rectangle, excluding panel padding.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when allocating, formatting or logging.
void play_view::draw_portrait(core::game &game, frame &frame,
                              const play::player &player, const rect &content,
                              float opacity) {
    play_view &state = *this;
    stage_image &image = state.portraits()[player.info.id];
    const std::string &path = play::expression_path(player, 0);

    if (path.empty()) {
        image = {};
        return;
    }

    const engine::gpu::texture_id texture = game.assets()->texture(path);

    if (texture == engine::gpu::texture_none) {
        image = {};
        return;
    }

    if (image.texture != texture) {
        const std::pair<int, int> size = game.gpu()->texture_size(texture);

        image = {
            .texture = texture,
            .width = static_cast<float>(size.first),
            .height = static_cast<float>(size.second),
        };
    }

    if (image.width <= 0.0F || image.height <= 0.0F) {
        return;
    }

    const float scale = std::min(character_fit_width / image.width,
                                 character_fit_height / image.height);

    const float width = std::max(1.0F, std::floor(image.width * scale));
    const float height = std::max(1.0F, std::floor(image.height * scale));

    const rect image_box{
        .x = content.x + std::round((content.w - width) * 0.5F),
        .y = content.y + std::round((content.h - height) * 0.5F),
        .w = width,
        .h = height,
    };

    engine::ui::image_style picture;

    picture.tint =
        engine::ui::color{.r = 255, .g = 255, .b = 255, .a = 255}.scaled_alpha(
            opacity);

    frame.surfaces().draw().image(image.texture, image_box, picture, 0.0F);
}

void play_view::draw_character_card(core::game &game, frame &frame,
                                    const play::player &player,
                                    const rect &card, float opacity) {
    play_view &state = *this;
    const card_geometry geom = card_geometry_for(card);

    card_surface_helpers::draw_card_face(frame, geom, {.opacity = opacity});

    state.draw_portrait(game, frame, player, geom.face, opacity);

    card_surface_helpers::draw_card_bar(
        frame, geom,
        {
            .name = display_character_name(player),
            .height = character_bar_height,
            .font = static_cast<int>(engine::ui::theme::body_size),
            .ellipsis = true,
            .opacity = opacity,
        });

    const rect nickname_body{
        .x = card.x,
        .y = card.y + character_card_height,
        .w = character_column_width,
        .h = character_nickname_height,
    };

    text_style nickname_style = engine::ui::make_text_style(
        static_cast<int>(engine::ui::theme::small_size),
        engine::ui::theme::body_text.scaled_alpha(opacity), text_align::Center,
        character_nickname_height);

    nickname_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 display_player_name(player), nickname_body,
                                 nickname_style);
}

void play_view::draw_characters(core::game &game, frame &frame, float opacity) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();
    const rect body = overlay_body(frame);

    const auto count = static_cast<std::uint32_t>(std::ranges::count_if(
        room.players, [&room](const play::player &player) {
            return play_present_character(room, player);
        }));

    if (count == 0) {
        play_shared_helpers::draw_empty(
            frame, body, engine::i18n::tr(engine::i18n::key::playNoCharacters),
            opacity);

        return;
    }

    // The grid is measured twice because the scroll bar's band and the row
    // count depend on each other: the widest fit says whether the cards
    // already overflow the panel, and only when they do the band comes off the
    // width, which can drop a column and needs one more row.
    const int widest = character_columns(body.w);

    const float pitch_y = character_card_height + character_nickname_height +
                          character_row_margin;

    const int widest_rows = (static_cast<int>(count) + widest - 1) / widest;
    const float widest_height = pitch_y * static_cast<float>(widest_rows);

    const float grid_width =
        engine::ui::widget_detail::scroll_content_width(body, widest_height);

    const int columns = character_columns(grid_width);
    const int row_count = (static_cast<int>(count) + columns - 1) / columns;
    const float content_height = pitch_y * static_cast<float>(row_count);

    const widget_id scroll_id = widget_key("play-characters-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, content_height);

    std::size_t index = 0;

    for (const play::player &player : room.players) {
        if (!play_present_character(room, player)) {
            continue;
        }

        const int column = static_cast<int>(index) % columns;
        const int row = static_cast<int>(index) / columns;
        ++index;

        const float x =
            body.x + (static_cast<float>(column) *
                      (character_column_width + character_column_margin));

        const float y = body.y + (static_cast<float>(row) * pitch_y) - offset;

        if (y + character_card_height + character_nickname_height < body.y ||
            y > body.bottom()) {
            continue;
        }

        state.draw_character_card(game, frame, player,
                                  {
                                      .x = x,
                                      .y = y,
                                      .w = character_column_width,
                                      .h = character_card_height,
                                  },
                                  opacity);
    }

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = content_height, .offset = offset},
        opacity);
}

void play_view::reset_hidden_modals(play::room &room) {
    play_view &state = *this;

    if (!state.admin_open()) {
        state.admin_modal_open() = false;
        state.kick_modal_open() = false;
        state.broadcast_modal_open() = false;
        state.broadcast_text().clear();

        // A playback keeps the play-script window open without the admin panel
        // behind it, so its Stop control stays reachable.
        if (!room.script.active) {
            state.script_open() = false;
            state.script_add_open() = false;
            state.script_delete_open() = false;
            state.script_dropdown_open() = false;
            state.script_teleport_dropdown_open() = false;
        }
    }

    if (!room.admin_logged) {
        state.kick_modal_open() = false;
        state.broadcast_modal_open() = false;
        state.broadcast_text().clear();
        state.script_open() = false;
        state.script_add_open() = false;
        state.script_delete_open() = false;
        state.script_dropdown_open() = false;
        state.script_teleport_dropdown_open() = false;
        state.items_admin().items_open = false;
        state.items_admin().editor_open = false;
        state.items_admin().remove_open = false;
    }
}

/// The admin panel, guarded against the modals that stack above it.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param flags Panel visibility flags deciding which overlays are active.
/// @throws std::bad_alloc when allocating state or buffers.
void play_view::draw_admin_layer(core::game &game, frame &frame,
                                 const panel_flags &flags) {
    play_view &state = *this;

    if (!state.admin().visible()) {
        return;
    }

    std::optional<input_block> modal_guard;

    if (flags.login || flags.kick || flags.broadcast || flags.bots ||
        flags.bots_add || flags.backpack || flags.backpack_give ||
        state.script().visible() || state.items_admin().items.visible()) {
        modal_guard.emplace(frame);
    }

    state.draw_panel(game, frame, state.admin().current, state.admin_open(),
                     engine::i18n::tr(engine::i18n::key::adminPanel),
                     &play_view::draw_admin);

    if (!state.admin_open()) {
        state.admin_modal_open() = false;
        state.kick_modal_open() = false;
        state.broadcast_modal_open() = false;
        state.bots_open() = false;
        state.bots_add_open() = false;
        state.items_admin().items_open = false;
        state.items_admin().editor_open = false;
        state.items_admin().remove_open = false;
    }
}

/// Forget the typed password the moment the login dialog is dismissed.
/// @param flags Panel visibility flags deciding which overlays are active.
/// @param login_was_open True to enable login was open; false to leave it off.
void play_view::reset_login_state(const panel_flags &flags,
                                  bool login_was_open) {
    play_view &state = *this;

    if (login_was_open && !flags.login) {
        state.admin_password().clear();
    }

    state.login_was_open() = flags.login;
}

/// One scrolling region of the play screen, the fade that carries it and the
/// flag that keeps it open. The offset lives in the engine's widget state keyed
/// by id, so a window that closed keeps the position its list was at and opens
/// again somewhere in the middle of content whose order may no longer mean
/// anything.
struct scroll_region {
    const fade *value;
    const bool *open;
    widget_id id;
};

/// Sends every region whose layer left the screen back to its top. They are
/// listed in one place because the panels and the modals draw from different
/// passes, and a region whose owner skipped its draw pass this frame still has
/// to be cleared.
/// @param frame Current UI frame whose surface draws the widgets.
void play_view::reset_hidden_scrolls(frame &frame) {
    play_view &state = *this;

    const std::array<scroll_region, 11> regions{
        scroll_region{
            .value = &state.characters(),
            .open = &state.characters_open(),
            .id = widget_key("play-characters-scroll"),
        },
        scroll_region{
            .value = &state.history(),
            .open = &state.history_open(),
            .id = widget_key("play-history-scroll"),
        },
        scroll_region{
            .value = &state.server(),
            .open = &state.server_open(),
            .id = widget_key("play-server-scroll"),
        },
        scroll_region{
            .value = &state.admin(),
            .open = &state.admin_open(),
            .id = widget_key("play-admin-scroll"),
        },
        scroll_region{
            .value = &state.kick(),
            .open = &state.kick_modal_open(),
            .id = widget_key("play-kick-scroll"),
        },
        scroll_region{
            .value = &state.bots(),
            .open = &state.bots_open(),
            .id = widget_key("play-bots-list-scroll"),
        },
        scroll_region{
            .value = &state.bots_add(),
            .open = &state.bots_add_open(),
            .id = widget_key("play-bots-add-scroll"),
        },
        scroll_region{
            .value = &state.script(),
            .open = &state.script_open(),
            .id = widget_key("play-script-scroll"),
        },
        scroll_region{
            .value = &state.items_admin().items,
            .open = &state.items_admin().items_open,
            .id = widget_key("play-items-scroll"),
        },
        scroll_region{
            .value = &state.items_admin().editor,
            .open = &state.items_admin().editor_open,
            .id = widget_key("play-items-editor-scroll"),
        },
        scroll_region{
            .value = &state.backpack().give(),
            .open = &state.backpack().give_open(),
            .id = widget_key("play-backpack-give-scroll"),
        },
    };

    for (const scroll_region &region : regions) {
        play_shared_helpers::scroll_reset_when_hidden(frame, *region.value,
                                                      *region.open, region.id);
    }
}

void play_view::draw_panel_layer(core::game &game, frame &frame,
                                 const panel_flags &flags,
                                 bool login_was_open) {
    play_view &state = *this;

    const bool login_open = flags.login;
    const bool kick_open = flags.kick;
    const bool broadcast_open = flags.broadcast;
    const bool bots_open = flags.bots;
    const bool bots_add_open = flags.bots_add;
    const bool script_open = flags.script;
    const bool script_add_open = flags.script_add;
    const bool script_delete_open = flags.script_delete;
    const bool items_open = flags.items;
    const bool items_editor_open = flags.items_editor;
    const bool items_remove_open = flags.items_remove;
    const bool backpack_give_open = flags.backpack_give;

    const std::array<overlay_entry, 17> overlays = {
        {
            {.value = &state.history(), .open = &state.history_open()},
            {.value = &state.characters(), .open = &state.characters_open()},
            {.value = &state.server(), .open = &state.server_open()},
            {.value = &state.admin(), .open = &state.admin_open()},
            {.value = &state.admin_login(), .open = &login_open},
            {.value = &state.kick(), .open = &kick_open},
            {.value = &state.broadcast(), .open = &broadcast_open},
            {.value = &state.bots(), .open = &bots_open},
            {.value = &state.bots_add(), .open = &bots_add_open},
            {.value = &state.script(), .open = &script_open},
            {.value = &state.script_add(), .open = &script_add_open},
            {.value = &state.script_delete(), .open = &script_delete_open},
            {.value = &state.items_admin().items, .open = &items_open},
            {.value = &state.items_admin().editor, .open = &items_editor_open},
            {.value = &state.items_admin().remove, .open = &items_remove_open},
            {
                .value = &state.items_backpack_panel(),
                .open = &state.items_backpack_open(),
            },
            {.value = &state.backpack().give(), .open = &backpack_give_open},
        },
    };

    for (const overlay_entry &entry : overlays) {
        entry.value->target = *entry.open ? 1.0F : 0.0F;
    }

    for (const overlay_entry &entry : overlays) {
        screen_helpers::advance_fade(frame, *entry.value);
    }

    const std::array<panel_entry, 4> panels = {
        {
            {
                .value = &state.history(),
                .open = &state.history_open(),
                .title = engine::i18n::key::playButtonHistory,
                .body = &play_view::draw_history,
            },
            {
                .value = &state.characters(),
                .open = &state.characters_open(),
                .title = engine::i18n::key::playButtonCharacters,
                .body = &play_view::draw_characters,
            },
            {
                .value = &state.server(),
                .open = &state.server_open(),
                .title = engine::i18n::key::playButtonServer,
                .body = &play_view::draw_server,
            },
            {
                .value = &state.items_backpack_panel(),
                .open = &state.items_backpack_open(),
                .title = engine::i18n::key::playButtonBackpack,
                .body = &play_view::draw_items_backpack,
            },
        },
    };

    for (const panel_entry &entry : panels) {
        if (entry.value->current <= 0.0F) {
            continue;
        }

        state.draw_panel(game, frame, entry.value->current, *entry.open,
                         engine::i18n::tr(entry.title), entry.body);
    }

    state.draw_admin_layer(game, frame, flags);

    if (state.admin_login().visible()) {
        frame.deferred().queue_popup([&game, &frame, &state, login_open,
                                      focus = login_open && !login_was_open] {
            state.draw_login_modal(game, frame, login_open, focus);
        });
    }
}

void play_view::draw_modal_layer(core::game &game, frame &frame,
                                 const panel_flags &flags) {
    play_view &state = *this;

    const bool kick_open = flags.kick;
    const bool broadcast_open = flags.broadcast;
    const bool bots_open = flags.bots;
    const bool bots_add_open = flags.bots_add;
    const bool script_open = flags.script;
    const bool script_add_open = flags.script_add;
    const bool script_delete_open = flags.script_delete;
    const bool items_open = flags.items;
    const bool items_editor_open = flags.items_editor;
    const bool items_remove_open = flags.items_remove;
    const bool backpack_give_open = flags.backpack_give;

    const std::array<modal_entry, 11> modals = {
        {
            {
                .value = &state.kick(),
                .open = &kick_open,
                .draw = &play_view::draw_kick_modal,
            },
            {
                .value = &state.broadcast(),
                .open = &broadcast_open,
                .draw = &play_view::draw_broadcast_modal,
            },
            {
                .value = &state.bots(),
                .open = &bots_open,
                .draw = &play_view::draw_bots_window,
            },
            {
                .value = &state.bots_add(),
                .open = &bots_add_open,
                .draw = &play_view::draw_bots_add_window,
            },
            {
                .value = &state.script(),
                .open = &script_open,
                .draw = &play_view::draw_play_script_window,
            },
            {
                .value = &state.script_add(),
                .open = &script_add_open,
                .draw = &play_view::draw_script_add_modal,
            },
            {
                .value = &state.script_delete(),
                .open = &script_delete_open,
                .draw = &play_view::draw_script_delete_modal,
            },
            {
                .value = &state.items_admin().items,
                .open = &items_open,
                .draw = &play_view::draw_items_window,
            },
            {
                .value = &state.items_admin().editor,
                .open = &items_editor_open,
                .draw = &play_view::draw_items_editor,
            },
            {
                .value = &state.items_admin().remove,
                .open = &items_remove_open,
                .draw = &play_view::draw_items_remove,
            },
            {
                .value = &state.backpack().give(),
                .open = &backpack_give_open,
                .draw = &play_view::draw_items_give_window,
            },
        },
    };

    for (const modal_entry &entry : modals) {
        if (entry.value->current <= 0.0F) {
            continue;
        }

        const bool modal_open = *entry.open;

        frame.deferred().queue_popup(
            [&game, &frame, &state, paint = entry.draw, modal_open] {
                (state.*paint)(game, frame, modal_open);
            });
    }
}

void play_view::draw_play_panels(core::game &game, frame &frame) {
    play_view &state = *this;

    if (game.active_play_room() == nullptr) {
        return;
    }

    play::room &room = *game.active_play_room();

    state.reset_hidden_modals(room);

    // The cascaded closures above are visible here, so a modal the panel
    // dropped on this frame is caught as soon as its fade runs out.
    state.reset_hidden_scrolls(frame);

    const bool admin_logged = room.admin_logged;
    const bool admin_open = state.admin_open();
    const bool replay = game.recordings().playback() != nullptr;

    const panel_flags flags = {
        .login = state.admin_modal_open() && admin_open,
        .kick = state.kick_modal_open() && admin_open && admin_logged,
        .broadcast = state.broadcast_modal_open() && admin_open && admin_logged,
        .bots = state.bots_open() && admin_open,
        .bots_add = state.bots_add_open() && admin_open,
        .script = state.script_open() && admin_logged &&
                  (admin_open || room.script.active),
        .script_add = state.script_add_open() && admin_logged &&
                      (admin_open || room.script.active),
        .script_delete = state.script_delete_open() && admin_logged &&
                         (admin_open || room.script.active),
        .items = state.items_admin().items_open && admin_open && admin_logged,
        .items_editor =
            state.items_admin().editor_open && admin_open && admin_logged,
        .items_remove =
            state.items_admin().remove_open && admin_open && admin_logged,
        .backpack = state.items_backpack_open() && !room.observer && !replay,
        .backpack_give = state.items_backpack_give_open() &&
                         state.items_backpack_open() && !room.observer &&
                         !replay,
    };

    if (state.items_backpack_open() && !flags.backpack) {
        state.close_items_backpack_open();
    }

    const bool login_was_open = state.login_was_open();

    state.draw_panel_layer(game, frame, flags, login_was_open);
    state.draw_modal_layer(game, frame, flags);
    state.reset_login_state(flags, login_was_open);
}
} // namespace manotete::game::ui
