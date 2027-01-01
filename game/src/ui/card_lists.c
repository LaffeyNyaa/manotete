#include "manotete/game/ui/card_lists.h"

#include <stddef.h>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/card_list_page.h"

const mano_card_list_spec_t *mano_card_lists_character_spec(void) {
    static const mano_card_list_spec_t spec = {
        MANO_SCREEN_CHARACTER_LIST,
        "menuCharacterEditor",
        sizeof("menuCharacterEditor") - 1U,
        "characterNew",
        sizeof("characterNew") - 1U,
        MANO_DIALOG_KIND_CHARACTER_IMPORT,
        "packageFilterCharacter",
        sizeof("packageFilterCharacter") - 1U,
        "manotetecharacter",
        0,
        "char-card",
        sizeof("char-card") - 1U,
        0,
        {162.0F, 242.0F, 12.0F},
        MANO_DELETE_KIND_CHARACTER,
        mano_card_list_page_collect_character_cards,
        mano_card_list_page_create_character_card,
        mano_card_list_page_enter_character_edit,
    };

    return &spec;
}

const mano_card_list_spec_t *mano_card_lists_map_spec(void) {
    static const mano_card_list_spec_t spec = {
        MANO_SCREEN_MAP_LIST,
        "menuMapEditor",
        sizeof("menuMapEditor") - 1U,
        "mapNew",
        sizeof("mapNew") - 1U,
        MANO_DIALOG_KIND_MAP_IMPORT,
        "packageFilterMap",
        sizeof("packageFilterMap") - 1U,
        "manotetemap",
        0,
        "map-card",
        sizeof("map-card") - 1U,
        0,
        {162.0F, 162.0F, 12.0F},
        MANO_DELETE_KIND_MAP,
        mano_card_list_page_collect_map_cards,
        mano_card_list_page_create_map_card,
        mano_card_list_page_enter_map_edit,
    };

    return &spec;
}

void mano_card_lists_draw_character_list(const mano_game_t *game,
                                         const mano_card_list_page_t *view) {
    mano_card_list_spec_t spec = *mano_card_lists_character_spec();
    spec.import_id = mano_widget_key("char-import", sizeof("char-import") - 1U);
    spec.scroll_id = mano_widget_key("char-list-scroll", 16);
    mano_card_list_page_draw(game, view, &spec);
}

void mano_card_lists_draw_map_list(const mano_game_t *game,
                                   const mano_card_list_page_t *view) {
    mano_card_list_spec_t spec = *mano_card_lists_map_spec();
    spec.import_id = mano_widget_key("map-import", sizeof("map-import") - 1U);
    spec.scroll_id = mano_widget_key("map-list-scroll", 15);
    mano_card_list_page_draw(game, view, &spec);
}
