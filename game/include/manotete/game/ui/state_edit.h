#ifndef MANOTETE_GAME_UI_STATE_EDIT_H
#define MANOTETE_GAME_UI_STATE_EDIT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui {
/// How much background text a map holds, sized for a few paragraphs of bot
/// context rather than a document; the editor's buffer commits into the map
/// at most this much minus one for the terminator.
inline constexpr std::size_t map_background_capacity = 4096;

/// Shared by the character and map card lists.
struct card_list_state {
    /// The card images of this visit have finished loading.
    bool assets_ready = false;

    /// The texture paths this list waits on, kept while it loads so a large
    /// list does not resolve every card's path again on every frame; cleared
    /// when the list is left and rebuilt when a package import changes it.
    std::vector<std::string> asset_paths;

    std::size_t asset_paths_revision = 0;

    fade assets_fade{.current = 0.0F, .target = 0.0F, .speed = 3.0F};

    fade delete_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade import_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade overwrite_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade message_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    std::size_t package_revision_seen = 0;
    float scroll = 0.0F;

    /// The texts latched when their dialog opened, so a panel that is still
    /// fading out keeps the message it was opened with instead of reading the
    /// shared text another result may already have replaced.
    std::string import_text;

    std::string overwrite_text;
    std::string message_text;
};

/// A list whose rows travel with its data while the mouse drags one.
struct reorder_list_view {
    bool dragging = false;
    bool moved = false;
    std::size_t dragged = 0;
    std::size_t drop = 0;
    float press_x = 0.0F;
    float press_y = 0.0F;

    /// True while the running drag was started by a touch long press, so it
    /// ends on finger release and never reports the original click.
    bool touch_drag = false;

    /// The drawn box of every item while a drag slides the others toward the
    /// slots it vacates; kept between frames so the movement stays smooth.
    std::vector<engine::ui::rect> slots;
};

struct character_state {
    std::size_t synced_character = SIZE_MAX;

    /// The character the view buffers were filled from.
    std::string synced_id;

    /// The expression images of this visit have finished loading.
    bool expressions_ready = false;

    /// Reveals the expression grid once its images finish loading.
    fade expressions_fade{.current = 0.0F, .target = 0.0F, .speed = 7.0F};

    reorder_list_view expressions;
    fade expression_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade terms_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade presets_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade delete_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade package_message_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /// Latched while the message dialog is shown, so its fade-out keeps the
    /// text it opened with; see `card_list_state`.
    std::string package_message_text;

    /// The preset the modal detail pane edits.
    std::size_t preset_index = 0;

    std::array<char, data::name_capacity> name{};
    std::array<char, 4> red{};
    std::array<char, 4> green{};
    std::array<char, 4> blue{};
    int gender_index = 1;
    int tts_index = 0;
    bool gender_open = false;
    bool tts_open = false;

    /// The gender and TTS dropdown labels and the language they were built
    /// for; the dropdown panel asks for them every frame it stays open, so
    /// rebuilding them per frame would allocate on every one of those frames.
    std::string options_language;

    std::shared_ptr<const std::vector<std::string>> gender_options;
    std::shared_ptr<const std::vector<std::string>> tts_options;
};

struct map_state {
    std::size_t synced_map = SIZE_MAX;

    /// The map thumbnail and every scene image have finished loading.
    bool canvas_ready = false;

    fade canvas_fade{.current = 0.0F, .target = 0.0F, .speed = 3.0F};

    std::vector<bool> ghosts;
    std::vector<link_card> places;

    /// One faded scene card and one faded link of the canvas.
    struct card_fade {
        link_card place;
        fade value{.current = 0.0F, .target = 0.0F, .speed = 5.0F};
    };

    struct link_fade {
        link_segment shape;
        fade value{.current = 0.0F, .target = 0.0F, .speed = 5.0F};
    };

    std::array<char, data::name_capacity> name{};

    /// The edited background text and the stored text the buffer was last
    /// filled from; the buffer commits into the map on focus loss like the
    /// name field, so typing does not rewrite the map's JSON every frame.
    std::array<char, map_background_capacity> background{};

    std::string background_sync;

    /// The text the background area edits, held between frames rather than
    /// rebuilt from the fixed buffer every frame: the area only takes a mutable
    /// string, and recreating the whole multi-line background each frame would
    /// copy and usually allocate it once per frame for a field that changes
    /// only while it is typed. The buffer stays authoritative, so this copy is
    /// refreshed wherever the buffer is filled and a text arriving from outside
    /// the area still reaches it.
    std::string background_edit_text;

    /// Set while the background area holds an uncommitted edit, so focus loss
    /// writes the map back only after a real change: a stored text longer
    /// than the buffer shows truncated and must not be shortened by merely
    /// visiting it.
    bool background_edited = false;

    /// The edited map's metadata and storeys as last seen, folded to hashes so
    /// the canvas re-measures only when the map changed; `floors` keeps the
    /// sorted storeys the dropdown and canvas draw.
    std::uint64_t meta_hash = 0;

    std::uint64_t floor_hash = 0;
    bool meta_ready = false;
    bool floor_hash_valid = false;
    std::vector<float> floors;

    bool spawn_open = false;
    bool floor_open = false;
    std::vector<card_fade> cards;
    std::vector<link_fade> lines;
    fade context_menu{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade delete_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade music_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade package_message_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /// Latched while the message dialog is shown, so its fade-out keeps the
    /// text it opened with; see `card_list_state`.
    std::string package_message_text;
};

struct scene_state {
    std::size_t synced_scene = SIZE_MAX;
    reorder_list_view adjacent;

    /// The scene image of this visit has finished loading.
    bool preview_ready = false;

    fade preview_fade{.current = 0.0F, .target = 0.0F, .speed = 5.0F};

    fade adjacent_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    std::array<char, data::name_capacity> name{};
    std::array<char, 32> x{};
    std::array<char, 32> y{};
    std::array<char, 32> z{};
    std::array<char, 32> yaw{};
    bool music_open = false;
    bool adjacent_open = false;

    /// The music dropdown labels, kept between frames while the panel is open;
    /// `music_labels_key` folds the track list and the language they were
    /// built for, so a changed map or locale rebuilds them.
    std::shared_ptr<const std::vector<std::string>> music_labels;

    std::uint64_t music_labels_key = 0;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STATE_EDIT_H
