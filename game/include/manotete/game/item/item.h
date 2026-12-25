#ifndef MANOTETE_GAME_ITEM_ITEM_H
#define MANOTETE_GAME_ITEM_ITEM_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::game::item {
inline constexpr std::size_t max_items = 256;
inline constexpr std::size_t item_name_capacity = 64;
inline constexpr std::size_t item_description_capacity = 1024;
inline constexpr std::size_t item_image_limit = 102400;
inline constexpr std::size_t hash_size = 32;

/// Where one item currently sits. A scene location names a map scene, a
/// unique-role location outlives whoever plays that role, and a player location
/// keeps the identity pair plus character name of a person or computer player.
enum class location_kind : std::uint8_t {
    Scene = 0,
    UniqueRole,
    Player,
};

/// The unique role one item location hangs on: the role's character id and the
/// display name it currently carries.
struct role_key {
    std::string_view character_id;
    std::string_view name;
};

/// The identity of one person or computer player as an item location keys it:
/// the persistent UUID, the nickname and the character currently played. The
/// UUID is empty where this machine cannot know it.
struct player_key {
    std::string_view uuid;
    std::string_view nickname;
    std::string_view character_name;
};

struct location {
    location_kind kind = location_kind::Scene;
    std::int32_t scene = 0;
    std::string character_id;
    std::string player_uuid;
    std::string nickname;
    std::string character_name;

    /// @throws std::bad_alloc when copying strings fails.
    [[nodiscard]] static location at_scene(std::int32_t index);

    /// @throws std::bad_alloc when copying the id or name fails.
    [[nodiscard]] static location at_role(const role_key &role);

    /// @throws std::bad_alloc when copying the identity strings fails.
    [[nodiscard]] static location at_player(const player_key &who);
};

struct definition {
    std::uint32_t id = 0;
    std::string name;
    std::string description;
    bool has_image = false;
    std::array<std::uint8_t, hash_size> image_hash{};
    std::uint32_t image_size = 0;
    location where;
};

/// The server-authoritative item actions a player may ask the room to run.
enum class action_kind : std::uint8_t {
    Show = 0,
    Give,
    Drop,
    Search,
};

/// One requested action's targets: the item it names, zero for a scene-wide
/// search, and the receiver player id a give names, zero otherwise. One struct
/// because two bare ids would compile swapped and move the wrong item.
struct action_request {
    std::uint32_t item = 0;
    std::uint32_t target = 0;
};

/// Whose view an action line renders for. Room is the public scene line,
/// Actor the initiating player's own line, and Target the receiver's line.
enum class action_view : std::uint8_t {
    Room = 0,
    Actor,
    Target,
};

/// One action outcome the server turns into a room system line. `found` tells a
/// search that picked something up from one that found nothing; the name and
/// description carry everything a receiver needs without looking up the item.
struct action_event {
    action_kind kind = action_kind::Show;
    action_view view = action_view::Room;
    std::uint32_t actor = 0;
    std::uint32_t item = 0;
    std::uint32_t target = 0;
    std::int32_t scene = 0;
    bool found = true;
    bool has_image = false;
    std::array<std::uint8_t, hash_size> image_hash{};
    std::uint32_t image_size = 0;
    std::string item_name;
    std::string item_description;
    std::string actor_name;
    std::string actor_nickname;
    std::string target_name;
};

/// True when `where` is the exact identity key of one person or computer
/// player: UUID, nickname and current character name all participate.
[[nodiscard]] bool same_player_identity(const location &where,
                                        std::string_view uuid,
                                        std::string_view nick,
                                        std::string_view character);

/// True when `where` names the same unique role id and display name.
[[nodiscard]] bool same_role_identity(const location &where,
                                      std::string_view role_id,
                                      std::string_view role_name);

/// True when both locations carry the same kind and complete location key.
[[nodiscard]] bool same_location(const location &left, const location &right);

/// Who may hold an item: the persistent UUID when this machine knows it, plus
/// the nickname and the character currently played. The UUID is empty for
/// another player in the room, which carries no UUID on the wire, so the shared
/// identity then falls back to the nickname and character pair.
struct holder_identity {
    std::string_view uuid;
    std::string_view nickname;
    std::string_view character_id;
    std::string_view character_name;
};

/// True when `where` is held by `holder`: a Player location matches the UUID
/// when both sides know it, or the nickname and character otherwise, while a
/// UniqueRole location matches the character the holder currently plays.
[[nodiscard]] bool held_by(const location &where,
                           const holder_identity &holder);

/// The indices of `items` that `holder` holds, in list order, so a backpack
/// view filters without repeating the location matching.
/// @throws std::bad_alloc when the result vector grows.
[[nodiscard]] std::vector<std::size_t>
held_indices(std::span<const definition> items, const holder_identity &holder);

/// The admin request one item outcome answers, so the item screen matches a
/// result to the dialog or row that asked for it.
enum class admin_action : std::uint8_t {
    Create = 0,
    Update,
    Delete,
    Action,
};

/// One authoritative admin item outcome the client keeps for the item screen:
/// the item it changed, whether the room accepted it and the localization key
/// of the reason it refused.
struct admin_result {
    std::uint64_t sequence = 0;
    bool ok = false;
    admin_action action = admin_action::Action;
    std::uint32_t item_id = 0;
    std::string reason_key;
};

/// One prepared item image the client offers to the room: the content hash,
/// its size and the catalog relative name an item definition carries.
struct image_upload {
    std::uint64_t sequence = 0;
    bool ok = false;
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
    std::string rel;
};

/// The relative name an item image takes in the content-addressed catalog.
/// @throws std::bad_alloc when the string grows.
[[nodiscard]] std::string
image_rel(const std::array<std::uint8_t, hash_size> &hash);
} // namespace manotete::game::item

#endif // MANOTETE_GAME_ITEM_ITEM_H
