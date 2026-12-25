#include "manotete/game/item/item_labels.h"

#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"

namespace manotete::game::item {
std::string location_text(const location &where, std::string_view scene_name) {
    switch (where.kind) {
    case location_kind::Scene: {
        const std::string scene = scene_name.empty()
                                      ? std::to_string(where.scene)
                                      : std::string(scene_name);

        return engine::i18n::format(engine::i18n::key::itemLocationScene,
                                    scene);
    }

    case location_kind::UniqueRole: {
        const std::string_view role =
            where.character_name.empty()
                ? std::string_view(where.character_id)
                : std::string_view(where.character_name);

        return engine::i18n::format(engine::i18n::key::itemLocationUniqueRole,
                                    role);
    }

    case location_kind::Player:
        if (where.nickname.empty()) {
            return where.character_name;
        }

        if (where.character_name.empty()) {
            return where.nickname;
        }

        return engine::i18n::format(engine::i18n::key::itemLocationPlayer,
                                    where.nickname, where.character_name);
    }

    return {};
}

std::string event_text(const action_event &event) {
    switch (event.kind) {
    case action_kind::Show:
        if (!event.actor_nickname.empty()) {
            if (event.item_description.empty()) {
                return engine::i18n::format(
                    engine::i18n::key::itemActionShowNick, event.actor_nickname,
                    event.actor_name, event.item_name);
            }

            return engine::i18n::format(
                engine::i18n::key::itemActionShowNickDescription,
                event.actor_nickname, event.actor_name, event.item_name,
                event.item_description);
        }

        if (event.item_description.empty()) {
            return engine::i18n::format(engine::i18n::key::itemActionShow,
                                        event.actor_name, event.item_name);
        }

        return engine::i18n::format(
            engine::i18n::key::itemActionShowDescription, event.actor_name,
            event.item_name, event.item_description);

    case action_kind::Give:
        if (event.view == action_view::Target) {
            return engine::i18n::format(engine::i18n::key::itemActionGiveTarget,
                                        event.actor_name, event.item_name);
        }

        return engine::i18n::format(engine::i18n::key::itemActionGiveActor,
                                    event.item_name, event.target_name);

    case action_kind::Drop:
        return engine::i18n::format(engine::i18n::key::itemActionDrop);

    case action_kind::Search:
        if (event.found) {
            return engine::i18n::format(engine::i18n::key::itemActionSearch,
                                        event.item_name);
        }

        return engine::i18n::format(engine::i18n::key::itemActionSearchNothing);
    }

    return {};
}
} // namespace manotete::game::item
