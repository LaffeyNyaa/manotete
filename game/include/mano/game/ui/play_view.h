#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/types.h"

#include "mano/game/ui/dialogue.h"
#include "mano/game/ui/fade.h"

namespace mano::game::ui {

/** One texture the play stage draws and the size it decoded to, so an image
    that did not change is not measured again. */
struct stage_image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    float width = 0.0f;
    float height = 0.0f;
};

/** One standing sprite frozen for the scene transition, with the position,
    framing and opacity it had on the last frame before the switch. */
struct play_sprite_snapshot {
    std::string path;
    float x = 0.5f;
    float alpha = 1.0f;
    bool humanoid = true;
};

/** The stage image and sprites of one frame, kept so a scene switch can fade
    the outgoing frame out instead of cutting to black. */
struct play_stage_snapshot {
    int scene = -1;
    std::string background;
    std::vector<play_sprite_snapshot> sprites;
};

enum class play_scene_fade { None, In, Out };

/** The black mask the play stage fades in and out around a scene switch; it
    only covers the background and sprites, never the interface. */
struct play_scene_transition {
    play_scene_fade phase = play_scene_fade::None;
    float alpha = 0.0f;
    play_stage_snapshot outgoing;
};

/** Seconds a play option menu fades in and out, matched to the scene switch
    mask so the options stay visible for the whole move transition. */
inline constexpr float menu_fade_seconds = 0.35f;

inline constexpr float menu_fade_speed = 1.0f / menu_fade_seconds;

/** What activating one option menu row does. */
enum class menu_option_kind { None, Move, Stand, Expression, Teleport };

/** One row of a play option menu, owning its label so the row stays valid
    after the scene or character data behind it changes mid-fade. */
struct menu_option_row {
    std::string label;
    engine::ui::widget_id id = 0;
    menu_option_kind kind = menu_option_kind::None;
    bool enabled = true;
    std::uint32_t value = 0;

    /** Width the label measured when the row was captured, so the draw pass
        does not measure every row again. */
    float text_width = 0.0f;
};

/** A top-screen notice; `y` survives between frames so the stack glides into
    its new places when an older notice leaves instead of snapping there. */
struct play_notice {
    enum class phase { FadeIn, Hold, FadeOut, Done };

    std::string text;
    float alpha = 0.0f;
    float hold = 0.0f;
    float y = 0.0f;
    bool y_known = false;
    phase current_phase = phase::FadeIn;
};

/** Label widths of the play HUD buttons, measured once because the labels and
    the font do not change while one room is shown. */
struct hud_metrics {
    float back = 0.0f;
    float admin = 0.0f;
    std::array<float, 5> actions{};
    std::array<float, 2> pause{};
};

/** Which play panels and menus are open, and the view data they need. */
struct play_state {
    bool history_open = false;
    bool characters_open = false;
    bool server_open = false;
    bool admin_open = false;
    bool admin_modal_open = false;
    bool kick_modal_open = false;
    bool move_menu_open = false;
    bool stand_menu_open = false;
    bool expression_menu_open = false;
    bool teleport_menu_open = false;

    /** The replay timeline strip dragged by the pointer. */
    bool timeline_dragging = false;

    bool timeline_was_paused = false;

    /** The background image of the stage and the path it was resolved from. */
    std::string background_src;

    stage_image background;

    /** Both standing expression images of each player, current first and
        previous second, by player id. */
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;

    /** The last live stage frame and the last scene it showed, so a scene
        switch can fade the outgoing frame before revealing the new one. */
    int stage_scene = -1;

    play_stage_snapshot stage_snapshot;
    play_scene_transition transition;

    /** The character card images of the character panel, by player id. */
    std::unordered_map<std::uint32_t, stage_image> portraits;

    fade history{0.0f, 0.0f, 5.0f};
    fade characters{0.0f, 0.0f, 8.0f};
    fade server{0.0f, 0.0f, 8.0f};
    fade admin{0.0f, 0.0f, 8.0f};
    fade admin_login{0.0f, 0.0f, 8.0f};
    fade kick{0.0f, 0.0f, 8.0f};
    fade menus{0.0f, 0.0f, menu_fade_speed};

    /** The option menu kept on screen while its fade runs out, so closing a
        menu fades its buttons instead of dropping them at once. */
    menu_option_kind menus_kind = menu_option_kind::None;

    /** Rows captured once on open and held until the fade ends, so a scene
        change cannot swap the options the player is still looking at. */
    std::vector<menu_option_row> menu_rows;

    /** Width of the widest row label, captured with the rows. */
    float menu_rows_width = 0.0f;

    fade voice_status{0.0f, 0.0f, 8.0f};
    fade moderation_notice{0.0f, 0.0f, 6.0f};
    std::string voice_status_text;
    std::string voice_status_next;
    bool voice_status_swapping = false;
    bool login_was_open = false;

    /** The typed chat line, the typed admin password and the notice text. */
    std::string chat;

    std::string admin_password;
    std::string moderation_notice_text;

    /** The dialog and menu labels, rebuilt into reused buffers every frame. */
    std::string expression_label;

    std::string send_label;
    std::string elided_label;

    /** The HUD button widths and whether they were measured yet. */
    hud_metrics hud;

    bool hud_measured = false;

    /** The typewriter of the shown utterance and the utterance it belongs to,
        so a new line restarts the reveal even when its text repeats. */
    typewriter dialog_typer;

    std::uint32_t dialog_generation = 0;

    /** The generation of the newest net notice already consumed into
        `notices`, so a later pass over the event deque shows nothing twice. */
    std::uint64_t notice_cursor = 0;

    std::vector<play_notice> notices;

    /** The formatted ping readout of the server table and the kick dialog,
        reused so no row formats its own string every frame. */
    std::array<char, 32> ping_text{};

    /** Entry heights of the history pass, measured once and reused by the
        draw pass instead of measuring every entry twice. */
    std::vector<float> history_heights;
};

} // namespace mano::game::ui
