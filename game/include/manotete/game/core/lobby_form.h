#ifndef MANOTETE_GAME_CORE_LOBBY_FORM_H
#define MANOTETE_GAME_CORE_LOBBY_FORM_H

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/core/settings.h"
#include "manotete/game/net/protocol.h"

namespace manotete::game::data {
struct character;
} // namespace manotete::game::data

namespace manotete::game::core {
class game;

inline constexpr std::size_t message_capacity = 160;

struct host_role {
    std::string character_id;
    bool unique = false;
};

struct lobby_state {
    std::array<char, net::name_capacity> room_name{};
    int capacity = 0;
    std::array<char, net::password_capacity> admin_password{};
    int port = 0;
    std::size_t map_index = 0;
    bool map_selected = false;
    std::size_t character_index = 0;
    std::array<char, net::name_capacity> join_address{};
    std::array<char, message_capacity> message{};

    /// The room supplies its own role list instead of each player's.
    bool host_roles = false;

    /// The room hosts computer players driven by the configured online chat
    /// model; the setting travels with the room configuration.
    bool bots = false;

    bool role_list_open = false;

    std::vector<host_role> prepared_roles;

    /// The role list as it was when the modal opened, for a rollback.
    std::vector<host_role> prepared_snapshot;
};

/// Owns the new-game and join lobby form and its role mapping.
class lobby_form {
  public:
    explicit lobby_form(game &owner);

    ~lobby_form();
    lobby_form(const lobby_form &) = delete;
    lobby_form &operator=(const lobby_form &) = delete;
    lobby_form(lobby_form &&) = delete;
    lobby_form &operator=(lobby_form &&) = delete;

    /// Copies the saved lobby roles whose character still exists into `roles`,
    /// in saved order, so the room form never offers a role for a deleted
    /// character.
    /// @param saved Roles persisted in the settings file.
    /// @param characters Characters currently in the store.
    /// @param roles Prepared role list to append to.
    /// @throws std::bad_alloc when appending allocates.
    static void
    assign_lobby_roles(const std::vector<lobby_role> &saved,
                       const std::vector<data::character> &characters,
                       std::vector<host_role> &roles);

    /// Redirects the saved lobby character and prepared roles to a character
    /// whose folder id changed; true when anything referenced the old id.
    /// @param old_id Folder id before the rename.
    /// @param new_id Folder id after the rename.
    /// @param saved Persisted options whose lobby fields are remapped.
    /// @return Whether a saved reference was changed.
    /// @throws std::bad_alloc when replacing an id allocates.
    bool remap_lobby_character(std::string_view old_id, std::string_view new_id,
                               settings &saved);

    /// Copies the saved new-game options into the lobby form.
    /// @param saved Persisted options to read.
    /// @param default_room_name Localized fallback room name.
    /// @throws std::bad_alloc when copying text allocates.
    void fill_from_settings(const settings &saved,
                            std::string_view default_room_name);

    /// Copies the lobby form into the saved options; an empty room name means
    /// the form was never filled, so the rest of its fields stay as saved.
    /// @param saved Persisted options to update.
    /// @param characters Characters currently in the store.
    /// @param nickname Current nickname buffer text.
    /// @throws std::bad_alloc when copying roles or text allocates.
    void store_to_settings(settings &saved,
                           const std::vector<data::character> &characters,
                           std::string_view nickname) const;

    /// Copies the saved new-game options into the host's room form.
    /// @param runtime Game instance whose settings, store and lobby form are
    /// used.
    /// @param map_index Index of the map the headless room starts on.
    static void fill_room(game &runtime, std::size_t map_index);

    [[nodiscard]] lobby_state &state();
    [[nodiscard]] const lobby_state &state() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_LOBBY_FORM_H
