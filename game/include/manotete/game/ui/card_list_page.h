#ifndef MANO_GAME_UI_CARD_LIST_PAGE_H
#define MANO_GAME_UI_CARD_LIST_PAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/screen_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_card_list_page mano_card_list_page_t;

/// A growable collection of card views, with `{items, count, capacity}`.
typedef struct mano_card_view_list {
    mano_card_view_t *items;
    size_t count;
    size_t capacity;
} mano_card_view_list_t;

/// Releases a card view list and zeroes it.
void mano_card_view_list_destroy(mano_card_view_list_t *list);

/// Appends a card view, growing the list when needed.
/// @return True on success, false on allocation failure.
bool mano_card_view_list_push(mano_card_view_list_t *list,
                              const mano_card_view_t *view);

/// One card list's labels, widget ids and callbacks, so the character and map
/// pages share one draw path.
typedef struct mano_card_list_spec {
    mano_screen_t screen;
    const char *title_key;
    size_t title_key_size;
    const char *plus_key;
    size_t plus_key_size;
    mano_dialog_kind_t import_kind;
    const char *import_filter_key;
    size_t import_filter_key_size;
    const char *import_extension;
    mano_widget_id_t import_id;
    const char *card_family;
    size_t card_family_size;
    mano_widget_id_t scroll_id;
    mano_card_grid_style_t style;
    mano_delete_kind_t delete_kind;
    void (*collect)(mano_game_t *game, mano_card_view_list_t *cards);
    size_t (*create)(mano_game_t *game);
    void (*open_edit)(mano_game_t *game, size_t index);
} mano_card_list_spec_t;

/// Creates the view state holding the list's asset paths and modal fades.
mano_card_list_page_t *mano_card_list_page_create(void);

/// Releases `view` and every path or latched text it owns. NULL is a no-op.
void mano_card_list_page_destroy(mano_card_list_page_t *view);

/// Draws one whole card list page and applies what the user did on it.
void mano_card_list_page_draw(mano_game_t *game, mano_card_list_page_t *view,
                              const mano_card_list_spec_t *spec);

/// Draws only the `Loading` label while the page's images settle.
void mano_card_list_page_draw_loading(mano_frame_t *frame,
                                      const mano_page_boxes_t *boxes);

/// Enters the character edit screen for `index`, resetting its editor state.
void mano_card_list_page_enter_character_edit(mano_game_t *game, size_t index);

/// Enters the map edit screen for `index`, keeping remembered floors.
void mano_card_list_page_enter_map_edit(mano_game_t *game, size_t index);

/// @return Width over height of `texture`, or 1 when it has no image.
float mano_card_list_page_image_aspect(const mano_game_t *game,
                                       mano_texture_id_t texture);

/// Collects one card per stored character, using its first expression sprite.
void mano_card_list_page_collect_character_cards(mano_game_t *game,
                                                 mano_card_view_list_t *cards);

/// Collects one card per stored map, using its thumbnail.
void mano_card_list_page_collect_map_cards(mano_game_t *game,
                                           mano_card_view_list_t *cards);

/// Creates a new character and returns its index.
size_t mano_card_list_page_create_character_card(mano_game_t *game);

/// Creates a new map and returns its index.
size_t mano_card_list_page_create_map_card(mano_game_t *game);

/// Updates the four modal fades and reports whether any dialog blocks input.
bool mano_card_list_page_update_modal_fades(mano_game_t *game,
                                            mano_frame_t *frame,
                                            mano_card_list_page_t *view);

/// Draws and applies the delete confirmation modal.
void mano_card_list_page_update_delete_modal(mano_game_t *game,
                                             mano_frame_t *frame,
                                             mano_card_list_page_t *view);

/// Draws and applies the package import, overwrite and message modals.
void mano_card_list_page_update_package_modals(mano_game_t *game,
                                               mano_frame_t *frame,
                                               mano_card_list_page_t *view);

/// Draws the page header, right-aligned Import action and panel frame.
void mano_card_list_page_draw_chrome(mano_game_t *game, mano_frame_t *frame,
                                     const mano_page_boxes_t *boxes,
                                     const mano_card_list_spec_t *spec);

/// Draws the scrolling wrapped card grid and routes its presses.
void mano_card_list_page_draw_grid(mano_game_t *game, mano_frame_t *frame,
                                   const mano_page_boxes_t *boxes,
                                   const mano_card_list_spec_t *spec,
                                   const mano_card_view_list_t *cards,
                                   float reveal);

#endif // MANO_GAME_UI_CARD_LIST_PAGE_H
