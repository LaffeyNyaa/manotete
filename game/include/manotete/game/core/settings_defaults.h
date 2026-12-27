#ifndef MANOTETE_GAME_CORE_SETTINGS_DEFAULTS_H
#define MANOTETE_GAME_CORE_SETTINGS_DEFAULTS_H

#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/core/settings.h"

namespace manotete::game::core {
/// Reads and repairs the stored settings document: each scalar keeps its
/// current value when the key is missing or its type moved, and every online
/// provider the file names is checked against the ones this build serves.
/// A stored provider id is only a hint, so an unknown one falls back instead of
/// reaching an endpoint that would throw from inside a computer player's turn.
struct settings_defaults {
    /// Names the setting a bad provider id came from and the id it falls back
    /// to. One struct because both are views: swapped, the log would blame the
    /// value it is about to write.
    struct provider_reset {
        std::string_view field;
        std::string_view fallback;
    };

    /// Resets a provider id nobody serves to the fallback it came from.
    /// @param provider Caller-owned id the load wrote into, reset in place.
    /// @param allowed Borrowed provider ids this build serves; all are views.
    /// @param reset Setting name and fallback for this id.
    /// @throws std::bad_alloc when formatting the log line allocates.
    static void
    reset_unknown_provider(std::string &provider,
                           std::span<const std::string_view> allowed,
                           provider_reset reset);

    /// Fills every online provider, model and bot field a fresh or loaded
    /// document left empty, so a first launch and a partially written file end
    /// up with the same usable defaults.
    /// @param target Caller-owned settings whose empty fields are filled.
    /// @throws std::bad_alloc when assigning a default allocates.
    static void fill_online_defaults(settings &target);

    /// Reads one optional size the display modes use.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param key Borrowed lookup or localization key; caller keeps ownership.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void load_number(const nlohmann::ordered_json &root,
                            std::string_view key, int &target);

    /// Reads one optional volume, keeping the current value when the key is
    /// missing or the stored type moved.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param key Borrowed lookup or localization key; caller keeps ownership.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void load_number(const nlohmann::ordered_json &root,
                            std::string_view key, float &target);

    /// Reads one optional switch, keeping the current value when the key is
    /// missing or the stored type moved.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param key Borrowed lookup or localization key; caller keeps ownership.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void load_flag(const nlohmann::ordered_json &root,
                          std::string_view key, bool &target);

    /// Reads one optional text field, keeping the current value when the key is
    /// missing or the stored type moved.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param key Borrowed lookup or localization key; caller keeps ownership.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void load_text(const nlohmann::ordered_json &root,
                          std::string_view key, std::string &target);

    /// Replaces the saved lobby roles with the ones the document lists, keeping
    /// only entries that name a character.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when the entry list grows.
    static void load_lobby_roles(const nlohmann::ordered_json &root,
                                 settings &target);

    /// Replaces the saved server list with the ones the document lists, capped
    /// at the list limit and keeping only entries that name an address.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when the entry list grows.
    static void load_lobby_servers(const nlohmann::ordered_json &root,
                                   settings &target);
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_SETTINGS_DEFAULTS_H
