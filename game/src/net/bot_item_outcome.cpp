#include "manotete/game/net/bot_item_outcome.h"

#include <algorithm>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server_ops.h"

namespace manotete::game::net::detail {
void bot_item_outcome::set_outcome(bot_action &action,
                                   const bot_item_call &call,
                                   bot_tool_result_kind kind, std::string text,
                                   std::string param, std::string target) {
    if (call.result_index >= action.results.size() ||
        call.result_index >= action.result_kinds.size()) {
        return;
    }

    action.results.at(call.result_index) = std::move(text);
    action.result_kinds.at(call.result_index) = kind;

    if (call.result_index < action.result_params.size()) {
        action.result_params.at(call.result_index) = std::move(param);
    }

    if (call.result_index < action.result_targets.size()) {
        action.result_targets.at(call.result_index) = std::move(target);
    }
}

void bot_item_outcome::set_error(bot_action &action, const bot_item_call &call,
                                 item_error error) {
    switch (error) {
    case item_error::NotFound:
        set_outcome(action, call, bot_tool_result_kind::ItemNotFound,
                    "No item has that id. Check the item lists in your current "
                    "situation.",
                    {}, {});

        return;

    case item_error::InvalidLocation:
        set_outcome(
            action, call, bot_tool_result_kind::ItemNotHeld,
            "You do not hold that item. Check the items you hold in your "
            "current situation.",
            {}, {});

        return;

    default:
        set_outcome(action, call, bot_tool_result_kind::ItemFailed,
                    "The item action could not be completed. Try again.", {},
                    {});

        return;
    }
}

std::vector<std::uint32_t>
bot_item_outcome::floor_ids(const std::vector<item::definition> &items,
                            std::int32_t scene) {
    std::vector<std::uint32_t> ids;

    for (const item::definition &entry : items) {
        if (entry.where.kind == item::location_kind::Scene &&
            entry.where.scene == scene) {
            ids.push_back(entry.id);
        }
    }

    return ids;
}

const item::definition *
bot_item_outcome::find_definition(const std::vector<item::definition> &items,
                                  std::uint32_t id) {
    const auto found = std::ranges::find_if(
        items, [id](const item::definition &entry) { return entry.id == id; });

    return found == items.end() ? nullptr : &*found;
}

const item::definition *
bot_item_outcome::found(const std::vector<item::definition> &items,
                        const std::vector<std::uint32_t> &floor_ids,
                        std::int32_t scene) {
    for (std::uint32_t id : floor_ids) {
        const item::definition *entry = find_definition(items, id);

        if (entry != nullptr &&
            (entry->where.kind != item::location_kind::Scene ||
             entry->where.scene != scene)) {
            return entry;
        }
    }

    return nullptr;
}

void bot_item_outcome::set_search_outcome(bot_action &action,
                                          const bot_item_call &call,
                                          const item::definition *picked) {
    if (picked == nullptr) {
        set_outcome(action, call, bot_tool_result_kind::ItemNothingFound,
                    "You found nothing.", {}, {});

        return;
    }

    const std::string label = bot_item_label(*picked);

    set_outcome(action, call, bot_tool_result_kind::ItemFound,
                "You found " + label + ".", label, {});
}

std::vector<bot_item_target> bot_item_outcome::targets(
    const std::vector<server_peer> &peers, const std::vector<server_bot> &bots,
    const std::vector<server_role> &roles, const server_bot &bot) {
    std::vector<bot_item_target> candidates;

    for (const server_peer &peer : peers) {
        const std::string_view name = wire_text(peer.info.character_name);

        if (holds_slot(peer) && peer.ingame && !peer.observer &&
            peer.info.scene == bot.info.scene && !name.empty()) {
            candidates.push_back({.name = name, .id = peer.id});
        }
    }

    for (const server_bot &other : bots) {
        if (other.player_id != bot.player_id && bot_in_room(other.status) &&
            other.info.scene == bot.info.scene &&
            !other.character_name.empty()) {
            candidates.push_back(
                {.name = other.character_name, .id = other.player_id});
        }
    }

    for (const server_role &role : roles) {
        if (role.unique && role.holder == 0U &&
            role.info.scene == bot.info.scene && !role.name.empty()) {
            candidates.push_back({.name = role.name, .id = role.virtual_id});
        }
    }

    return candidates;
}

std::uint32_t bot_item_outcome::resolve_target(
    const std::vector<server_peer> &peers, const std::vector<server_bot> &bots,
    const std::vector<server_role> &roles, const server_bot &bot,
    const bot_item_call &call, std::string &target_name) {
    const std::string folded = data::name_folded(call.target);

    if (folded.empty()) {
        return 0U;
    }

    if (folded == data::name_folded(bot.character_name)) {
        return bot.player_id;
    }

    const std::vector<bot_item_target> candidates =
        targets(peers, bots, roles, bot);

    for (const bot_item_target &candidate : candidates) {
        if (data::name_folded(candidate.name) == folded) {
            target_name.assign(candidate.name);
            return candidate.id;
        }
    }

    return 0U;
}

bool bot_item_outcome::give_target_ready(bot_action &action,
                                         const bot_item_call &call,
                                         std::uint32_t self_id,
                                         std::uint32_t target_id) {
    if (target_id == self_id) {
        set_outcome(action, call, bot_tool_result_kind::ItemTargetSelf,
                    "You cannot give an item to yourself.", {}, {});

        return false;
    }

    if (target_id == 0U) {
        set_outcome(action, call, bot_tool_result_kind::ItemTargetNotFound,
                    "No one in this scene has that character name. Check the "
                    "present characters in your current situation.",
                    {}, {});

        return false;
    }

    return true;
}

void bot_item_outcome::set_action_outcome(bot_action &action,
                                          const bot_item_call &call,
                                          const item::definition *entry,
                                          std::string_view target_name) {
    const std::string label =
        entry != nullptr ? bot_item_label(*entry) : std::string{};

    if (call.kind == item::action_kind::Show) {
        set_outcome(action, call, bot_tool_result_kind::ItemShown,
                    "You showed " + label + ".", label, {});

        return;
    }

    if (call.kind == item::action_kind::Give) {
        std::string text{"You gave "};
        text += label;
        text += " to ";
        text += target_name;
        text += '.';

        set_outcome(action, call, bot_tool_result_kind::ItemGiven,
                    std::move(text), label, std::string(target_name));

        return;
    }

    set_outcome(action, call, bot_tool_result_kind::ItemDropped,
                "You dropped " + label + " here.", label, {});
}
} // namespace manotete::game::net::detail
