#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_INTERNAL_TYPES_H

namespace manotete::game::ui::online_config_fields {
/// The scroll offset and fade of the voice rows, bundled so the two adjacent
/// floats cannot trade places at a call site.
struct voice_row_layout {
    float offset;
    float alpha;
};
} // namespace manotete::game::ui::online_config_fields

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_INTERNAL_TYPES_H
