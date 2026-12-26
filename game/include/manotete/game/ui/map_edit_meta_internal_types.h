#ifndef MANOTETE_GAME_UI_MAP_EDIT_META_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MAP_EDIT_META_INTERNAL_TYPES_H

namespace manotete::game::ui {
/// The heights the metadata column lays its rows out from, all measured from
/// the fonts the current bake provides.
struct meta_heights {
    float background_box_height;
    float background_top;
    float content_height;
    float message_top;
    float message_height;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_META_INTERNAL_TYPES_H
