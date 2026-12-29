#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/menu_page.h"
#include "manotete/game/ui/screen_host.h"

#define MANO_MENU_COLUMN_WIDTH 220.0F
#define MANO_MENU_VERSION_GAP 8.0F

#define MANO_MENU_ENTRY(id_text, key_text, action_fn)                          \
    {.id = id_text,                                                            \
     .id_size = sizeof(id_text) - 1U,                                          \
     .key = key_text,                                                          \
     .key_size = sizeof(key_text) - 1U,                                        \
     .action = action_fn}

static const mano_menu_page_entry_t left_rows[5] = {
    MANO_MENU_ENTRY("menu-new", "menuNewGame", mano_menu_page_enter_new_game),
    MANO_MENU_ENTRY("menu-join", "menuJoinGame",
                    mano_menu_page_enter_join_game),
    MANO_MENU_ENTRY("menu-settings", "menuSettings",
                    mano_menu_page_enter_settings),
    MANO_MENU_ENTRY("menu-about", "menuAbout", mano_menu_page_enter_about),
    MANO_MENU_ENTRY("menu-exit", "menuQuit", mano_menu_page_quit_game),
};

static const mano_menu_page_entry_t right_rows[4] = {
    MANO_MENU_ENTRY("menu-characters", "menuCharacterEditor",
                    mano_menu_page_enter_character_editor),
    MANO_MENU_ENTRY("menu-maps", "menuMapEditor",
                    mano_menu_page_enter_map_editor),
    MANO_MENU_ENTRY("menu-script", "menuScriptEditor",
                    mano_menu_page_enter_script_editor),
    MANO_MENU_ENTRY("menu-recordings", "menuRecordingManager",
                    mano_menu_page_enter_recordings),
};

void mano_screen_host_draw_menu(const mano_screen_host_t *host) {
    mano_game_t *game = mano_screen_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const mano_frame_metrics_t *metrics = mano_frame_metrics_of(frame);
    const float width = (float)mano_frame_metrics_dp_width(metrics);
    const float height = (float)mano_frame_metrics_dp_height(metrics);
    const float version_top = mano_menu_page_version_top(height);
    const float column_bottom = version_top + MANO_MENU_PAGE_VERSION_HEIGHT;

    mano_game_draw_menu_background(game);

    const mano_text_style_t style = mano_make_text_style(
        16, mano_color_rgb(0x6F6F7CU, 255U), MANO_TEXT_ALIGN_RIGHT,
        MANO_MENU_PAGE_VERSION_HEIGHT, MANO_FONT_FACE_BODY);

    const char *version = mano_game_version(game);
    const size_t version_size = strlen(version);
    char *badge = malloc(version_size + 2U);

    if (badge == NULL) {
        return;
    }

    badge[0] = 'V';
    memcpy(badge + 1U, version, version_size);
    badge[version_size + 1U] = '\0';

    const mano_rect_t left_view = {
        .x = MANO_MENU_PAGE_COLUMN_MARGIN,
        .y = 0.0F,
        .w = MANO_MENU_COLUMN_WIDTH,
        .h = column_bottom > 0.0F ? column_bottom : 0.0F,
    };

    const float right_top = version_top - MANO_MENU_VERSION_GAP;

    const mano_rect_t right_view = {
        .x = width - MANO_MENU_PAGE_COLUMN_MARGIN - MANO_MENU_COLUMN_WIDTH,
        .y = 0.0F,
        .w = MANO_MENU_COLUMN_WIDTH,
        .h = right_top > 0.0F ? right_top : 0.0F,
    };

    mano_menu_page_draw_column(game, mano_widget_key("menu-column-left", 16),
                               left_view, left_rows, 5U);

    mano_menu_page_draw_column(game, mano_widget_key("menu-column-right", 17),
                               right_view, right_rows, 4U);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    mano_text_engine_draw(mano_surface_painter_text(painter),
                          mano_surface_painter_draw(painter), badge,
                          strlen(badge),
                          (mano_rect_t){.x = right_view.x,
                                        .y = version_top,
                                        .w = MANO_MENU_COLUMN_WIDTH,
                                        .h = MANO_MENU_PAGE_VERSION_HEIGHT},
                          &style);

    mano_menu_page_draw_repository_link(game, badge, strlen(badge), &style);
    free(badge);
}
