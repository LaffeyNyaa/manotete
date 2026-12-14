#ifndef MANOTETE_GAME_UI_STATE_JOIN_H
#define MANOTETE_GAME_UI_STATE_JOIN_H

#include <cstddef>
#include <string>

#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/online_api_dialog.h"

namespace manotete::game::ui {
struct join_state {
    int variant = 0;

    /** Fades the window across variant swaps, so the connecting and preview
        panels swap without popping; it runs out first when the shown variant
        no longer matches the session's. */
    struct fade fade{.current = 0.0f, .target = 0.0f, .speed = 5.0f};

    /** The saved server the list has selected, by settings index. */
    std::size_t selected = 0;

    /** The saved servers were probed since the list was shown, so reopening the
        screen starts a fresh round instead of showing stale results. */
    bool refreshed = false;

    /** The preview cancel or failure back button starts leaving; the session is
        released and the list fades back once the view reaches zero. */
    bool leave_pending = false;

    /** Seconds left in the double-click window of a server row, and the row it
        belongs to. */
    float click_timer = 0.0f;

    std::size_t click_index = static_cast<std::size_t>(-1);

    /** The add-server dialog: address field, validation line and focus flag. */
    struct fade add_modal{.current = 0.0f, .target = 0.0f, .speed = 8.0f};
    std::string add_address;
    std::string add_error;
    bool add_focus = false;

    /** The delete confirmation dialog; its text is latched when opened so it
        keeps the same row through the fade out. */
    struct fade delete_modal{.current = 0.0f, .target = 0.0f, .speed = 8.0f};
    std::size_t delete_index = 0;
    std::string delete_text;
};

struct new_game_state {
    online_api_state online;

    /** The host form has been filled from the stored lobby options. */
    bool synced = false;

    std::string room_text;

    std::string password_text;
    std::string capacity_text;
    std::string port_text;

    /** The map thumbnails of this visit have finished loading. */
    bool maps_ready = false;

    /** Fades the map cards in once their thumbnails are in VRAM. */
    fade maps_fade{.current = 0.0f, .target = 0.0f, .speed = 7.0f};

    bool role_add_open = false;
    int role_add_index = 0;
    bool role_add_dropdown_open = false;

    /** The role list and its add dialog fade in and out as a whole, so the
        window stays drawn with its controls fading until the fade reaches
        zero instead of popping away. */
    fade role_list_modal{.current = 0.0f, .target = 0.0f, .speed = 8.0f};

    fade role_add_modal{.current = 0.0f, .target = 0.0f, .speed = 8.0f};

    /** A cancelled role list rolls its edits back only after the fade, so the
        rows do not change visibly while the window fades out. */
    bool role_list_cancelled = false;

    bool floor_open = false;
};

/** The role picker shown after a player has reached a room. */
struct role_select_state {
    float scroll = 0.0f;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STATE_JOIN_H
