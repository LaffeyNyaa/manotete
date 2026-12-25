#ifndef MANOTETE_GAME_UI_PLAY_ITEMS_ADMIN_H
#define MANOTETE_GAME_UI_PLAY_ITEMS_ADMIN_H

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/item/item.h"
#include "manotete/game/ui/fade.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// The item management window, its editor and the delete confirmation, kept as
/// one internal data block so the play view owns their fades, open flags and
/// the draft an operator is editing. Members take no trailing underscore
/// because this is a data block, not a class with its own header and source.
struct items_admin_state {
    fade items{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade editor{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade remove{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    bool items_open = false;
    bool editor_open = false;
    bool remove_open = false;

    /// Whether the editor is changing an existing item rather than adding one.
    bool editing = false;

    /// The item being edited: its id and image survive an edit, while its
    /// name, description and location come from the fields below on save.
    item::definition draft{};

    std::string name;
    std::string description;

    /// The item image's catalog file name, empty while it has no image.
    std::string image_name;

    /// The newest prepared image already folded into the draft, so a result
    /// picked up once is never applied twice.
    std::uint64_t image_sequence = 0;

    /// A validation message or a mapped item error shown under the fields.
    std::string editor_error;

    /// True between a submitted save and the room's answer, so a second press
    /// cannot create a duplicate item.
    bool submitted = false;

    /// The item outcome sequence the current submission was sent against, so a
    /// result that predates it is never mistaken for its answer.
    std::uint64_t result_sequence = 0;

    /// The item a delete confirmation would remove, and the name it shows.
    std::uint32_t remove_id = 0;

    std::string remove_name;

    /// The localized text of the newest item outcome, shown in the list window.
    std::string feedback;

    std::uint64_t feedback_seen = 0;

    /// The location options, built once when the editor opens so a player
    /// joining mid-edit cannot shift the selected row under the pointer.
    std::vector<std::string> location_labels;

    std::vector<item::location> location_values;

    /// The location dropdown's transient panel and picked row. They live here
    /// rather than in a form.h `dropdown_state` because this header is reached
    /// through `form.h` and must not depend on it.
    bool location_open = false;

    std::optional<std::size_t> location_selected;
};

/// State changes the item windows share between their two source files: the
/// editor and its location options live in one, the list and the delete
/// confirmation in the other.
struct items_admin_helpers {
    /// Opens the editor on an empty item, with the location options rebuilt
    /// from the room's scenes, unique roles and connected players.
    static void open_add(items_admin_state &state, core::game &game);

    /// Opens the editor on an existing item, keeping its id and image and
    /// appending its location when nobody currently offers it.
    static void open_edit(items_admin_state &state, core::game &game,
                          const item::definition &entry);

    /// Asks for confirmation before removing `entry`.
    static void open_remove(items_admin_state &state,
                            const item::definition &entry);

    /// Drops the editor's draft and transient upload state without closing it.
    static void reset_editor(items_admin_state &state);

    /// The catalog file name of a prepared image, the last segment of its
    /// relative name.
    static std::string_view image_file_name(std::string_view rel);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_ITEMS_ADMIN_H
