#ifndef MANOTETE_GAME_UI_RECORDING_MANAGER_H
#define MANOTETE_GAME_UI_RECORDING_MANAGER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/game/ui/state.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/** Tracks whether the details panel is fading to or from the current entry,
    so the entry is only swapped once the panel is transparent. */
enum class recording_details_phase : std::uint8_t { None, Out, In };

/** Matches the menu background subtitle transition so selection changes feel
    like the rest of the UI. */
inline constexpr float recording_detail_fade_in_seconds = 0.25F;

inline constexpr float recording_detail_fade_out_seconds = 0.3F;

/** The recording manager screen's own view data. */
struct recording_manager_state {
    /** The library operation the screen last started, so a failed result can be
        reported under the dialog that asked for it. */
    enum class action : std::uint8_t {
        None = 0,
        Rename,
        Delete,
        Import,
        Export,
    };

    std::size_t selected = 0;
    float list_scroll = 0.0F;
    bool rename_open = false;
    bool delete_open = false;
    bool name_focus = false;
    std::array<char, 160> name{};
    fade rename_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade delete_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /** The selection shown on the last frame, so a new selection is scrolled
        into view and its thumbnail starts decoding before its first draw. */
    std::string shown_directory;

    /** The directory whose details are painted; it lags the selection until
        the outgoing details are fully transparent. */
    std::string details_directory;

    /** Full path of the painted thumbnail, including the recording directory,
        so sibling recordings with the same thumbnail name cannot reuse a
        stale fade or texture. */
    std::string thumbnail_path_shown;

    recording_details_phase details_phase = recording_details_phase::None;

    fade details_fade{
        .current = 0.0F,
        .target = 0.0F,
        .speed = 1.0F / recording_detail_fade_in_seconds,
    };

    fade thumbnail_fade{
        .current = 0.0F,
        .target = 0.0F,
        .speed = 1.0F / recording_detail_fade_in_seconds,
    };

    action pending_action = action::None;

    /** The selected row is scrolled back into view on this frame. */
    bool reveal_selection = true;
};

/** Enters the recording manager, releasing whatever screen state it still
    holds and starting a fresh background scan. */
void enter_recording_manager(core::state &game);

/** Draws the recording manager screen. */
void draw_recording_manager(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_RECORDING_MANAGER_H
