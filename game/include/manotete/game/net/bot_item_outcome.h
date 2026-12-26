#ifndef MANOTETE_GAME_NET_BOT_ITEM_OUTCOME_H
#define MANOTETE_GAME_NET_BOT_ITEM_OUTCOME_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_item_outcome_types.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_types.h"

namespace manotete::game::net::detail {
/// The item half of a bot reply: the tools resolve and execute against the
/// room's authoritative item state, then rewrite the placeholder feedback the
/// brain appended into the outcome the model and the admin window read.
class bot_item_outcome {
  public:
    /// Rewrites one placeholder result of `action` into the item outcome.
    /// @param action The reply action whose parallel result vectors are
    /// written.
    /// @param call The item call the outcome answers.
    /// @param kind The result kind the model reads back.
    /// @param text The English text handed to the model.
    /// @param param The result parameter the display line formats.
    /// @param target The receiver a give names, empty for every other action.
    static void set_outcome(bot_action &action, const bot_item_call &call,
                            bot_tool_result_kind kind, std::string text,
                            std::string param, std::string target);

    /// Turns one refused action into the text the model reads back.
    /// @param action The reply action whose result is rewritten.
    /// @param call The refused item call.
    /// @param error The refusal the room reported.
    static void set_error(bot_action &action, const bot_item_call &call,
                          item_error error);

    /// The ids of the items lying on `scene`'s floor before a search runs.
    /// @param items The room's authoritative item definitions.
    /// @param scene The scene the searcher stands in.
    /// @return The floor ids, in definition order.
    /// @throws std::bad_alloc when collecting the ids allocates.
    [[nodiscard]] static std::vector<std::uint32_t>
    floor_ids(const std::vector<item::definition> &items, std::int32_t scene);

    /// @param items The room's authoritative item definitions.
    /// @param id The item id to resolve.
    /// @return The definition carrying `id`, or null when no item has it.
    [[nodiscard]] static const item::definition *
    find_definition(const std::vector<item::definition> &items,
                    std::uint32_t id);

    /// The item a search picked up: the first floor id that no longer lies on
    /// the searcher's floor, because the search moved it to the searcher.
    /// @param items The room's item definitions after the search ran.
    /// @param floor_ids The ids that lay on the floor before the search ran.
    /// @param scene The scene the searcher stands in.
    /// @return The picked-up definition, or null when nothing was found.
    [[nodiscard]] static const item::definition *
    found(const std::vector<item::definition> &items,
          const std::vector<std::uint32_t> &floor_ids, std::int32_t scene);

    /// Writes the outcome of a finished search.
    /// @param action The reply action whose result is rewritten.
    /// @param call The search call that ran.
    /// @param picked The item the search moved to the searcher, or null.
    static void set_search_outcome(bot_action &action,
                                   const bot_item_call &call,
                                   const item::definition *picked);

    /// The same-scene presences one give may name, in the order the room
    /// resolves them: joined peers, the room's other bots, then unheld unique
    /// roles.
    /// @param peers The room's joined peers.
    /// @param bots The room's bot players.
    /// @param roles The room's roles, unique and shared alike.
    /// @param bot The bot that issued the call.
    /// @return The nameable presences.
    /// @throws std::bad_alloc when collecting the candidates allocates.
    [[nodiscard]] static std::vector<bot_item_target>
    targets(const std::vector<server_peer> &peers,
            const std::vector<server_bot> &bots,
            const std::vector<server_role> &roles, const server_bot &bot);

    /// The receiver one give names: the bot itself when the call folded its own
    /// name, otherwise the first same-scene presence with that name.
    /// @param peers The room's joined peers.
    /// @param bots The room's bot players.
    /// @param roles The room's roles, unique and shared alike.
    /// @param bot The bot that issued the call.
    /// @param call The give whose receiver is resolved.
    /// @param target_name Receives the stored spelling of the receiver.
    /// @return The receiver id, or `0` when nobody present carries that name.
    /// @throws std::bad_alloc when collecting the candidates allocates.
    [[nodiscard]] static std::uint32_t
    resolve_target(const std::vector<server_peer> &peers,
                   const std::vector<server_bot> &bots,
                   const std::vector<server_role> &roles, const server_bot &bot,
                   const bot_item_call &call, std::string &target_name);

    /// Writes the refusal for a give whose receiver is the bot itself or nobody
    /// present.
    /// @param action The reply action whose result is rewritten.
    /// @param call The give that is checked.
    /// @param self_id The issuing bot's own player id.
    /// @param target_id The resolved receiver id.
    /// @return True when the give may run.
    [[nodiscard]] static bool give_target_ready(bot_action &action,
                                                const bot_item_call &call,
                                                std::uint32_t self_id,
                                                std::uint32_t target_id);

    /// Writes the outcome of a successful targeted action; a give also names
    /// the receiver in the text the model reads back.
    /// @param action The reply action whose result is rewritten.
    /// @param call The action that ran.
    /// @param entry The definition the action touched, or null when it is gone.
    /// @param target_name The receiver a give names, empty otherwise.
    static void set_action_outcome(bot_action &action,
                                   const bot_item_call &call,
                                   const item::definition *entry,
                                   std::string_view target_name);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_ITEM_OUTCOME_H
