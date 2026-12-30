#ifndef MANO_GAME_UI_CARD_LIST_PAGE_TYPES_H
#define MANO_GAME_UI_CARD_LIST_PAGE_TYPES_H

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

#endif // MANO_GAME_UI_CARD_LIST_PAGE_TYPES_H
