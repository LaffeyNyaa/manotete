#include <math.h>
#include <string.h>

#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_CHARACTER_COLUMN_WIDTH 160.0F
#define MANO_PLAY_CHARACTER_COLUMN_MARGIN 12.0F
#define MANO_PLAY_CHARACTER_ROW_MARGIN 16.0F
#define MANO_PLAY_CHARACTER_CARD_HEIGHT 242.0F
#define MANO_PLAY_CHARACTER_FIT_WIDTH 158.0F
#define MANO_PLAY_CHARACTER_FIT_HEIGHT 238.0F
#define MANO_PLAY_CHARACTER_BAR_HEIGHT 28.0F
#define MANO_PLAY_CHARACTER_NICKNAME_HEIGHT 24.0F

typedef struct mano_play_overlay_entry {
    mano_fade_t *value;
    const bool *open;
} mano_play_overlay_entry_t;

typedef struct mano_play_panel_entry {
    const mano_fade_t *value;
    const bool *open;
    const char *title;
    void (*body)(mano_play_view_t *, mano_game_t *, mano_frame_t *, float);
} mano_play_panel_entry_t;

typedef enum mano_play_modal_kind {
    MANO_PLAY_MODAL_KICK = 0,
    MANO_PLAY_MODAL_BROADCAST,
    MANO_PLAY_MODAL_BOTS,
    MANO_PLAY_MODAL_BOTS_ADD,
    MANO_PLAY_MODAL_SCRIPT,
    MANO_PLAY_MODAL_SCRIPT_ADD,
    MANO_PLAY_MODAL_SCRIPT_DELETE,
    MANO_PLAY_MODAL_ITEMS,
    MANO_PLAY_MODAL_ITEMS_EDITOR,
    MANO_PLAY_MODAL_ITEMS_REMOVE,
    MANO_PLAY_MODAL_BACKPACK_GIVE,
    MANO_PLAY_MODAL_LOGIN,
} mano_play_modal_kind_t;

typedef struct mano_play_modal_args {
    mano_play_view_t *view;
    mano_game_t *game;
    mano_frame_t *frame;
    bool open;
    bool focus_input;
    mano_play_modal_kind_t kind;
} mano_play_modal_args_t;

static int play_character_columns(float available) {
    const float pitch_x =
        MANO_PLAY_CHARACTER_COLUMN_WIDTH + MANO_PLAY_CHARACTER_COLUMN_MARGIN;

    return (int)fmaxf(
        1.0F,
        floorf((available + MANO_PLAY_CHARACTER_COLUMN_MARGIN) / pitch_x));
}

void mano_play_view_draw_panel(mano_play_view_t *view, mano_game_t *game,
                               mano_frame_t *frame, float opacity, bool *open,
                               const char *title, size_t title_size,
                               void (*body)(mano_play_view_t *, mano_game_t *,
                                            mano_frame_t *, float)) {
    mano_input_block_t *guard = NULL;

    if (!*open) {
        guard = mano_input_block_create(frame);
    }

    if (opacity > 0.0F) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
            mano_color_scaled_alpha(mano_play_overlay_dim, opacity));
    }

    if (mano_screen_page_header(frame, title, title_size, true, opacity)) {
        *open = false;

        if (guard == NULL) {
            guard = mano_input_block_create(frame);
        }
    }

    body(view, game, frame, opacity);
    mano_input_block_destroy(guard);
}

void mano_play_view_draw_portrait(mano_play_view_t *view,
                                  const mano_game_t *game,
                                  const mano_frame_t *frame,
                                  const mano_play_player_t *player,
                                  mano_rect_t content, float opacity) {
    (void)view;
    const char *path = mano_play_rules_expression_path(player, 0U);

    if (path == NULL || path[0] == '\0') {
        return;
    }

    const mano_asset_cache_t *assets = mano_game_assets(game);
    const mano_renderer_t *gpu = mano_game_gpu(game);

    if (assets == NULL || gpu == NULL) {
        return;
    }

    const mano_texture_id_t texture = mano_asset_cache_texture(
        (mano_asset_cache_t *)assets, path, strlen(path));

    if (texture == MANO_TEXTURE_NONE) {
        return;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size((mano_renderer_t *)gpu, texture);

    if (size.width <= 0 || size.height <= 0) {
        return;
    }

    const float width = (float)size.width;
    const float height = (float)size.height;

    const float scale = fminf(MANO_PLAY_CHARACTER_FIT_WIDTH / width,
                              MANO_PLAY_CHARACTER_FIT_HEIGHT / height);

    const float w = fmaxf(1.0F, floorf(width * scale));
    const float h = fmaxf(1.0F, floorf(height * scale));

    const mano_rect_t image_box = {
        content.x + roundf((content.w - w) * 0.5F),
        content.y + roundf((content.h - h) * 0.5F),
        w,
        h,
    };

    const mano_image_style_t picture = {
        .tint = mano_color_scaled_alpha((mano_color_t){255U, 255U, 255U, 255U},
                                        opacity),
    };

    mano_draw_list_image(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                         texture, image_box, picture, 0.0F);
}

static void play_draw_character_card(mano_play_view_t *view, mano_game_t *game,
                                     mano_frame_t *frame,
                                     const mano_play_player_t *player,
                                     mano_rect_t card, float opacity) {
    const mano_card_geometry_t geom =
        mano_card_geometry_for(card, MANO_THEME_CONTROL_RADIUS);

    const mano_card_face_look_t look = {.opacity = opacity};
    mano_card_surface_draw_face(frame, &geom, &look);
    mano_play_view_draw_portrait(view, game, frame, player, geom.face, opacity);
    const char *character = mano_play_display_character_name(player);

    const mano_card_bar_look_t bar = {
        .name = character,
        .name_size = strlen(character),
        .tint = mano_theme_body_text,
        .height = MANO_PLAY_CHARACTER_BAR_HEIGHT,
        .font = MANO_THEME_BODY_SIZE,
        .ellipsis = true,
        .opacity = opacity,
    };

    mano_card_surface_draw_bar(frame, &geom, &bar);
    const char *nickname = mano_play_display_player_name(player);

    const mano_rect_t nickname_body = {
        card.x,
        card.y + MANO_PLAY_CHARACTER_CARD_HEIGHT,
        MANO_PLAY_CHARACTER_COLUMN_WIDTH,
        MANO_PLAY_CHARACTER_NICKNAME_HEIGHT,
    };

    mano_text_style_t nickname_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_CENTER, MANO_PLAY_CHARACTER_NICKNAME_HEIGHT,
        MANO_FONT_FACE_BODY);

    nickname_style.ellipsis = true;

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          nickname, strlen(nickname), nickname_body,
                          &nickname_style);
}

void mano_play_view_draw_characters(mano_play_view_t *view, mano_game_t *game,
                                    mano_frame_t *frame, float opacity) {
    (void)view;
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const mano_rect_t body = mano_play_overlay_body(frame);
    uint32_t count = 0U;

    for (size_t index = 0U; index < room->players.count; ++index) {
        if (mano_play_present_character(room, &room->players.items[index])) {
            ++count;
        }
    }

    if (count == 0U) {
        const char *empty = mano_play_tr("playNoCharacters");
        mano_play_empty_state(frame, body, empty, strlen(empty), opacity);
        return;
    }

    // The grid is measured twice because the scroll bar's band and the row
    // count depend on each other: the widest fit says whether the cards
    // already overflow the panel, and only when they do the band comes off the
    // width, which can drop a column and needs one more row.
    const int widest = play_character_columns(body.w);

    const float pitch_y = MANO_PLAY_CHARACTER_CARD_HEIGHT +
                          MANO_PLAY_CHARACTER_NICKNAME_HEIGHT +
                          MANO_PLAY_CHARACTER_ROW_MARGIN;

    const int widest_rows = ((int)count + widest - 1) / widest;
    const float widest_height = pitch_y * (float)widest_rows;
    const float grid_width = mano_scroll_content_width(body, widest_height);
    const int columns = play_character_columns(grid_width);
    const int row_count = ((int)count + columns - 1) / columns;
    const float content_height = pitch_y * (float)row_count;

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-characters-scroll", sizeof("play-characters-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, body, content_height);

    size_t index = 0U;

    for (size_t player_index = 0U; player_index < room->players.count;
         ++player_index) {
        const mano_play_player_t *player = &room->players.items[player_index];

        if (!mano_play_present_character(room, player)) {
            continue;
        }

        const int column = (int)(index % (size_t)columns);
        const int row = (int)(index / (size_t)columns);
        ++index;

        const float x =
            body.x + ((float)column * (MANO_PLAY_CHARACTER_COLUMN_WIDTH +
                                       MANO_PLAY_CHARACTER_COLUMN_MARGIN));

        const float y = body.y + ((float)row * pitch_y) - offset;

        if (y + MANO_PLAY_CHARACTER_CARD_HEIGHT +
                    MANO_PLAY_CHARACTER_NICKNAME_HEIGHT <
                body.y ||
            y > mano_rect_bottom(body)) {
            continue;
        }

        play_draw_character_card(view, game, frame, player,
                                 (mano_rect_t){
                                     x,
                                     y,
                                     MANO_PLAY_CHARACTER_COLUMN_WIDTH,
                                     MANO_PLAY_CHARACTER_CARD_HEIGHT,
                                 },
                                 opacity);
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);
}

void mano_play_view_reset_hidden_modals(mano_play_view_t *view,
                                        const mano_play_room_t *room) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    if (!state->admin_open) {
        state->admin_modal_open = false;
        state->kick_modal_open = false;
        state->broadcast_modal_open = false;
        (void)mano_play_text_clear(&state->broadcast_text);

        // A playback keeps the play-script window open without the admin panel
        // behind it, so its Stop control stays reachable.
        if (!room->script.active) {
            state->script_panel.open = false;
            state->script_panel.add_open = false;
            state->script_panel.remove_open = false;
            state->script_panel.dropdown_open = false;
            state->script_panel.teleport_dropdown_open = false;
        }
    }

    if (!room->admin_logged) {
        state->kick_modal_open = false;
        state->broadcast_modal_open = false;
        (void)mano_play_text_clear(&state->broadcast_text);
        state->script_panel.open = false;
        state->script_panel.add_open = false;
        state->script_panel.remove_open = false;
        state->script_panel.dropdown_open = false;
        state->script_panel.teleport_dropdown_open = false;
        state->items_admin.items_open = false;
        state->items_admin.editor_open = false;
        state->items_admin.remove_open = false;
    }
}

void mano_play_view_draw_admin_layer(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     mano_play_panel_flags_t flags) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    if (!mano_play_fade_visible(&state->admin)) {
        return;
    }

    mano_input_block_t *modal_guard = NULL;

    if (flags.login || flags.kick || flags.broadcast || flags.bots ||
        flags.bots_add || flags.backpack || flags.backpack_give ||
        mano_play_fade_visible(&state->script_panel.fade) ||
        mano_play_fade_visible(&state->items_admin.items)) {
        modal_guard = mano_input_block_create(frame);
    }

    const char *title = mano_play_tr("adminPanel");

    mano_play_view_draw_panel(view, game, frame, state->admin.target,
                              &state->admin_open, title, strlen(title),
                              mano_play_view_draw_admin);

    if (!state->admin_open) {
        state->admin_modal_open = false;
        state->kick_modal_open = false;
        state->broadcast_modal_open = false;
        state->bots_open = false;
        state->bots_add_open = false;
        state->items_admin.items_open = false;
        state->items_admin.editor_open = false;
        state->items_admin.remove_open = false;
    }

    mano_input_block_destroy(modal_guard);
}

void mano_play_view_reset_login_state(mano_play_view_t *view,
                                      const mano_play_panel_flags_t *flags,
                                      bool login_was_open) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    if (login_was_open && !flags->login) {
        (void)mano_play_text_clear(&state->admin_password);
    }

    state->login_was_open = flags->login;
}

void mano_play_view_reset_hidden_scrolls(mano_play_view_t *view,
                                         const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    const mano_play_overlay_entry_t regions[] = {
        {&state->characters, &state->characters_open},
        {&state->history_view.fade, &state->history_view.open},
        {&state->server, &state->server_open},
        {&state->admin, &state->admin_open},
        {&state->kick, &state->kick_modal_open},
        {&state->bots, &state->bots_open},
        {&state->bots_add, &state->bots_add_open},
        {&state->script_panel.fade, &state->script_panel.open},
        {&state->items_admin.items, &state->items_admin.items_open},
        {&state->items_admin.editor, &state->items_admin.editor_open},
        {&state->backpack.give, &state->backpack.give_open},
    };

    const char *const names[] = {
        "play-characters-scroll",    "play-history-scroll",
        "play-server-scroll",        "play-admin-scroll",
        "play-kick-scroll",          "play-bots-list-scroll",
        "play-bots-add-scroll",      "play-script-scroll",
        "play-items-scroll",         "play-items-editor-scroll",
        "play-backpack-give-scroll",
    };

    for (size_t index = 0U; index < sizeof(regions) / sizeof(regions[0]);
         ++index) {
        const mano_widget_id_t id =
            mano_widget_key(names[index], strlen(names[index]));

        mano_play_scroll_reset_when_hidden(frame, regions[index].value,
                                           *regions[index].open, id);
    }
}

static void play_modal_popup(void *userdata) {
    const mano_play_modal_args_t *args =
        (const mano_play_modal_args_t *)userdata;

    switch (args->kind) {
    case MANO_PLAY_MODAL_KICK:
        mano_play_view_draw_kick_modal(args->view, args->game, args->frame,
                                       args->open);

        break;
    case MANO_PLAY_MODAL_BROADCAST:
        mano_play_view_draw_broadcast_modal(args->view, args->game, args->frame,
                                            args->open);

        break;
    case MANO_PLAY_MODAL_BOTS:
        mano_play_view_draw_bots_window(args->view, args->game, args->frame,
                                        args->open);

        break;
    case MANO_PLAY_MODAL_BOTS_ADD:
        mano_play_view_draw_bots_add_window(args->view, args->game, args->frame,
                                            args->open);

        break;
    case MANO_PLAY_MODAL_SCRIPT:
        mano_play_view_draw_play_script_window(args->view, args->game,
                                               args->frame, args->open);

        break;
    case MANO_PLAY_MODAL_SCRIPT_ADD:
        mano_play_view_draw_script_add_modal(args->view, args->game,
                                             args->frame, args->open);

        break;
    case MANO_PLAY_MODAL_SCRIPT_DELETE:
        mano_play_view_draw_script_delete_modal(args->view, args->game,
                                                args->frame, args->open);

        break;
    case MANO_PLAY_MODAL_ITEMS:
        mano_play_view_draw_items_window(args->view, args->game, args->frame,
                                         args->open);

        break;
    case MANO_PLAY_MODAL_ITEMS_EDITOR:
        mano_play_view_draw_items_editor(args->view, args->game, args->frame,
                                         args->open);

        break;
    case MANO_PLAY_MODAL_ITEMS_REMOVE:
        mano_play_view_draw_items_remove(args->view, args->game, args->frame,
                                         args->open);

        break;
    case MANO_PLAY_MODAL_BACKPACK_GIVE:
        mano_play_view_draw_items_give_window(args->view, args->game,
                                              args->frame, args->open);

        break;
    case MANO_PLAY_MODAL_LOGIN:
        mano_play_view_draw_login_modal(args->view, args->game, args->frame,
                                        args->open, args->focus_input);

        break;
    }
}

static void play_login_popup(void *userdata) { play_modal_popup(userdata); }

static void play_draw_panel_layer(mano_play_view_t *view, mano_game_t *game,
                                  mano_frame_t *frame,
                                  mano_play_panel_flags_t flags,
                                  bool login_was_open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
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

    const mano_play_overlay_entry_t overlays[] = {
        {&state->history_view.fade, &state->history_view.open},
        {&state->characters, &state->characters_open},
        {&state->server, &state->server_open},
        {&state->admin, &state->admin_open},
        {&state->admin_login, &login_open},
        {&state->kick, &kick_open},
        {&state->broadcast, &broadcast_open},
        {&state->bots, &bots_open},
        {&state->bots_add, &bots_add_open},
        {&state->script_panel.fade, &script_open},
        {&state->script_panel.add, &script_add_open},
        {&state->script_panel.remove, &script_delete_open},
        {&state->items_admin.items, &items_open},
        {&state->items_admin.editor, &items_editor_open},
        {&state->items_admin.remove, &items_remove_open},
        {&state->backpack.panel, &state->backpack.open},
        {&state->backpack.give, &backpack_give_open},
    };

    for (size_t index = 0U; index < sizeof(overlays) / sizeof(overlays[0]);
         ++index) {
        overlays[index].value->target = *overlays[index].open ? 1.0F : 0.0F;
    }

    for (size_t index = 0U; index < sizeof(overlays) / sizeof(overlays[0]);
         ++index) {
        mano_screen_advance_fade(frame, overlays[index].value);
    }

    const char *const titles[] = {
        "playButtonHistory",
        "playButtonCharacters",
        "playButtonServer",
        "playButtonBackpack",
    };

    const mano_fade_t *const panel_fades[] = {
        &state->history_view.fade,
        &state->characters,
        &state->server,
        &state->backpack.panel,
    };

    bool *const panel_opens[] = {
        &state->history_view.open,
        &state->characters_open,
        &state->server_open,
        &state->backpack.open,
    };

    void (*const panel_bodies[])(mano_play_view_t *, mano_game_t *,
                                 mano_frame_t *, float) = {
        mano_play_view_draw_history,
        mano_play_view_draw_characters,
        mano_play_view_draw_server,
        mano_play_view_draw_items_backpack,
    };

    for (size_t index = 0U; index < 4U; ++index) {
        if (panel_fades[index]->target <= 0.0F) {
            continue;
        }

        const char *title = mano_play_tr(titles[index]);

        mano_play_view_draw_panel(view, game, frame, panel_fades[index]->target,
                                  panel_opens[index], title, strlen(title),
                                  panel_bodies[index]);
    }

    mano_play_view_draw_admin_layer(view, game, frame, flags);

    if (mano_play_fade_visible(&state->admin_login)) {
        mano_play_modal_args_t args = {
            .view = view,
            .game = game,
            .frame = frame,
            .open = login_open,
            .focus_input = login_open && !login_was_open,
            .kind = MANO_PLAY_MODAL_LOGIN,
        };

        mano_deferred_layers_queue_popup(mano_frame_deferred(frame),
                                         play_login_popup, &args);
    }
}

static void play_draw_modal_layer(mano_play_view_t *view, mano_game_t *game,
                                  mano_frame_t *frame,
                                  mano_play_panel_flags_t flags) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    const bool modal_opens[] = {
        flags.kick,          flags.broadcast,     flags.bots,
        flags.bots_add,      flags.script,        flags.script_add,
        flags.script_delete, flags.items,         flags.items_editor,
        flags.items_remove,  flags.backpack_give,
    };

    const mano_fade_t *const fades[] = {
        &state->kick,
        &state->broadcast,
        &state->bots,
        &state->bots_add,
        &state->script_panel.fade,
        &state->script_panel.add,
        &state->script_panel.remove,
        &state->items_admin.items,
        &state->items_admin.editor,
        &state->items_admin.remove,
        &state->backpack.give,
    };

    const mano_play_modal_kind_t kinds[] = {
        MANO_PLAY_MODAL_KICK,          MANO_PLAY_MODAL_BROADCAST,
        MANO_PLAY_MODAL_BOTS,          MANO_PLAY_MODAL_BOTS_ADD,
        MANO_PLAY_MODAL_SCRIPT,        MANO_PLAY_MODAL_SCRIPT_ADD,
        MANO_PLAY_MODAL_SCRIPT_DELETE, MANO_PLAY_MODAL_ITEMS,
        MANO_PLAY_MODAL_ITEMS_EDITOR,  MANO_PLAY_MODAL_ITEMS_REMOVE,
        MANO_PLAY_MODAL_BACKPACK_GIVE,
    };

    for (size_t index = 0U; index < 11U; ++index) {
        if (fades[index]->target <= 0.0F) {
            continue;
        }

        mano_play_modal_args_t args = {
            .view = view,
            .game = game,
            .frame = frame,
            .open = modal_opens[index],
            .kind = kinds[index],
        };

        mano_deferred_layers_queue_popup(mano_frame_deferred(frame),
                                         play_modal_popup, &args);
    }
}

void mano_play_view_draw_play_panels(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    mano_play_view_reset_hidden_modals(view, (mano_play_room_t *)room);
    // The cascaded popups above are visible here, so a modal the panel
    // dropped on this frame is caught as soon as its fade runs out.
    mano_play_view_reset_hidden_scrolls(view, frame);

    const bool admin_logged = room->admin_logged;
    const bool admin_open = state->admin_open;
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const bool replay =
        recordings != NULL && mano_recording_flow_playback(recordings) != NULL;

    const bool backpack_allowed =
        state->backpack.open && !room->observer && !replay;

    const mano_play_panel_flags_t flags = {
        .login = state->admin_modal_open && admin_open,
        .kick = state->kick_modal_open && admin_open && admin_logged,
        .broadcast = state->broadcast_modal_open && admin_open && admin_logged,
        .bots = state->bots_open && admin_open,
        .bots_add = state->bots_add_open && admin_open,
        .script = state->script_panel.open && admin_logged &&
                  (admin_open || room->script.active),
        .script_add = state->script_panel.add_open && admin_logged &&
                      (admin_open || room->script.active),
        .script_delete = state->script_panel.remove_open && admin_logged &&
                         (admin_open || room->script.active),
        .items = state->items_admin.items_open && admin_open && admin_logged,
        .items_editor =
            state->items_admin.editor_open && admin_open && admin_logged,
        .items_remove =
            state->items_admin.remove_open && admin_open && admin_logged,
        .backpack = backpack_allowed,
        .backpack_give = state->backpack.give_open && backpack_allowed,
    };

    if (state->backpack.open && !flags.backpack) {
        state->backpack.open = false;
    }

    const bool login_was_open = state->login_was_open;
    play_draw_panel_layer(view, game, frame, flags, login_was_open);
    play_draw_modal_layer(view, game, frame, flags);
    mano_play_view_reset_login_state(view, &flags, login_was_open);
}
