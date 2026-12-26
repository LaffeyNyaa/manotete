#include <cstddef>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/card_list_page.h"
#include "manotete/game/ui/card_lists_internal_types.h"
#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
void ui::screen_host::draw_character_list() const {
    core::game &game = owner();

    detail::card_list_page::draw(
        game, {
                  .screen = core::screen::CharacterList,
                  .title = engine::i18n::key::menuCharacterEditor,
                  .plus_label = engine::i18n::key::characterNew,
                  .import_kind = core::dialog_kind::CharacterImport,
                  .import_filter = engine::i18n::key::packageFilterCharacter,
                  .import_extension = "manotetecharacter",
                  .import_id = engine::ui::widget_key("char-import"),
                  .card_family = "char-card",
                  .scroll_id = engine::ui::widget_key("char-list-scroll"),
                  .style = {.width = 162.0F, .height = 242.0F, .gap = 12.0F},

                  .delete_kind = core::delete_kind::Character,
                  .collect = detail::card_list_page::collect_character_cards,
                  .create = detail::card_list_page::create_character_card,
                  .open_edit = detail::card_list_page::enter_character_edit,
              });
}

void ui::screen_host::draw_map_list() const {
    core::game &game = owner();

    detail::card_list_page::draw(
        game, {
                  .screen = core::screen::MapList,
                  .title = engine::i18n::key::menuMapEditor,
                  .plus_label = engine::i18n::key::mapNew,
                  .import_kind = core::dialog_kind::MapImport,
                  .import_filter = engine::i18n::key::packageFilterMap,
                  .import_extension = "manotetemap",
                  .import_id = engine::ui::widget_key("map-import"),
                  .card_family = "map-card",
                  .scroll_id = engine::ui::widget_key("map-list-scroll"),
                  .style = {.width = 162.0F, .height = 162.0F, .gap = 12.0F},

                  .delete_kind = core::delete_kind::Map,
                  .collect = detail::card_list_page::collect_map_cards,
                  .create = detail::card_list_page::create_map_card,
                  .open_edit = detail::card_list_page::enter_map_edit,
              });
}
} // namespace manotete::game::ui
