#ifndef MANO_GAME_UI_MENU_PAGE_H
#define MANO_GAME_UI_MENU_PAGE_H

#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

typedef struct mano_game mano_game_t;

/// One row of a menu column: its stable widget name, localized key and action.
typedef struct mano_menu_page_entry {
    const char *id;
    size_t id_size;
    const char *key;
    size_t key_size;
    void (*action)(mano_game_t *game);
} mano_menu_page_entry_t;

#define MANO_MENU_PAGE_COLUMN_MARGIN 20.0F
#define MANO_MENU_PAGE_VERSION_HEIGHT 19.0F

/// @return The top of the version badge for a frame `height` dp tall.
float mano_menu_page_version_top(float height);

void mano_menu_page_enter_settings(mano_game_t *game);
void mano_menu_page_enter_about(mano_game_t *game);
void mano_menu_page_enter_new_game(mano_game_t *game);
void mano_menu_page_enter_join_game(mano_game_t *game);
void mano_menu_page_quit_game(mano_game_t *game);
void mano_menu_page_enter_character_editor(mano_game_t *game);
void mano_menu_page_enter_map_editor(mano_game_t *game);
void mano_menu_page_enter_script_editor(mano_game_t *game);
void mano_menu_page_enter_recordings(mano_game_t *game);

/// Draws one button column, scrolling it when the frame is too short.
void mano_menu_page_draw_column(const mano_game_t *game, mano_widget_id_t id,
                                mano_rect_t view,
                                const mano_menu_page_entry_t *rows,
                                size_t row_count);

/// Draws the repository icon and the version badge beside it.
void mano_menu_page_draw_repository_link(const mano_game_t *game,
                                         const char *version,
                                         size_t version_size,
                                         const mano_text_style_t *style);

#endif // MANO_GAME_UI_MENU_PAGE_H
