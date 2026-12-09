#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"

namespace manotete::game::ui {

/** One texture the play stage draws and the size it decoded to, so an image
    that did not change is not measured again. */
struct stage_image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    float width = 0.0f;
    float height = 0.0f;
};

/** The staged actors of a running script, kept between frames and between
    lines: an actor the next line still stages keeps its image, position and
    opacity, so moving on to the next dialogue holds the stage still, and only
    an image that really changed cross-fades. */
struct play_script_actor {
    std::string sprite;
    stage_image image;
    stage_image previous;
    float expression_fade = 1.0f;
    float x = 0.5f;
    float target_x = 0.5f;
    float x_velocity = 0.0f;
    float alpha = 0.0f;
    float target_alpha = 0.0f;
    bool previous_valid = false;
    bool humanoid = true;
    bool previous_humanoid = true;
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
enum class menu_option_kind {
    None,
    Move,
    Stand,
    Expression,
    Tone,
    Preset,
    Teleport
};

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

/** One conversation line the bots window keeps for one computer player,
    copied from the session log so pruning the shared log cannot pull a line
    out of the pane while it is on screen. */
struct bot_view_entry {
    std::uint32_t ordinal = 0;
    net::bot_entry_kind kind = net::bot_entry_kind::Heard;
    std::string speaker;
    std::string text;
};

/** The conversation pane of one computer player: the lines merged so far, how
    many extra history pages the window revealed, whether the newest page
    was already asked for while nothing had arrived, the scroll the pane
    animates on, and the lines still playing their appear animation. */
struct bot_window_view {
    std::vector<bot_view_entry> entries;
    int pages = 0;
    bool newest_requested = false;

    /** The newest ordinal the pane showed last frame and the scroll range it
        had, so a line that arrives while the pane already sat at its bottom
        keeps the view pinned there instead of jumping off older history. */
    std::uint32_t newest_seen = 0;

    float maximum_seen = 0.0f;

    /** The pane's logical scroll target, the offset the pane paints and the
        paint offset's velocity: the paint value follows the target on the
        stage's critically damped spring, so a wheel step glides there. All
        three stay per bot, so selecting another computer player resumes each
        conversation where it was left instead of bleeding one pane's scroll
        into another's. */
    float scroll_target = 0.0f;

    float scroll_offset = 0.0f;
    float scroll_velocity = 0.0f;

    /** Seconds since each line still playing its appear animation first
        arrived, by ordinal. Only a line that arrived live while the window
        was watching its pane enters here, and the map drops each one once
        the animation finished, so history pages and already-seen ordinals
        never replay it and the map never grows with the conversation. */
    std::unordered_map<std::uint32_t, float> appear;
};

/** Label widths of the play HUD buttons, measured once because the labels and
    the font do not change while one room is shown. */
struct hud_metrics {
    float back = 0.0f;
    float admin = 0.0f;
    std::array<float, 5> actions{};
    std::array<float, 2> pause{};
};

/** One measured text block of a history line: a whole unvoiced line, or one
    utterance that carries its voice control beside it. `offset` is the distance
    from the record's first block, so the draw pass reuses the measurement
    instead of summing the heights again. */
struct history_block {
    std::string text;
    float height = 0.0f;
    float offset = 0.0f;
    std::uint32_t utterance = 0;
};

/** One measured history line, kept so a line already on screen is not wrapped
    again; `source_hash` folds every field its blocks were built from, so a line
    rewritten in place is rebuilt while untouched neighbours are reused. */
struct history_layout_entry {
    std::uint64_t id = 0;
    std::uint64_t source_hash = 0;
    float entry_height = 0.0f;
    std::vector<history_block> blocks;
};

/** The measured history and the configuration it was wrapped for. The room's
    history revision avoids hashing lines on idle frames, while language, width
    and scale changes re-measure the whole list because they move the wrap and
    the localized annotations. */
struct history_layout_view {
    float width = 0.0f;
    float scale = 0.0f;
    std::string language;
    std::uint64_t revision = 0;
    std::vector<history_layout_entry> entries;
};

/** Which play panels and menus are open, and the view data they need. */
struct play_state {
    bool history_open = false;
    bool characters_open = false;
    bool server_open = false;
    bool admin_open = false;
    bool admin_modal_open = false;
    bool kick_modal_open = false;
    bool bots_open = false;
    bool bots_add_open = false;
    bool broadcast_modal_open = false;
    bool script_open = false;
    bool script_add_open = false;
    bool script_delete_open = false;
    bool script_dropdown_open = false;
    bool script_teleport_dropdown_open = false;
    bool move_menu_open = false;
    bool stand_menu_open = false;
    bool expression_menu_open = false;
    bool tone_menu_open = false;
    bool preset_menu_open = false;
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

    /** The play-script window: the script row selected on the left, the library
        script chosen in the add dialog, and the scene everybody moves to once
        the playback ends, -1 for none. */
    std::string script_selected;

    std::string script_add_choice;

    int script_teleport = -1;

    /** What the play-script window last read from its driver: the entry list,
        the playing script's name and the details counts line keep their last
        value and are read again only on a change or on the refresh interval,
        so a window that stays open through a whole playback does not rebuild
        them every frame. */
    std::vector<play::script_entry> script_entries;

    std::string script_playing_name;

    std::string script_counts;

    std::uint32_t script_counts_scenes = 0;
    std::uint32_t script_counts_lines = 0;

    /** Seconds left until the cached reads are taken again; a submitted action
        sets it to zero so the next frame reflects the room at once. */
    float script_refresh_delay = 0.0f;

    /** Whether the cached entry list has been read at least once, so a window
        just opened does not draw empty for a frame. */
    bool script_entries_valid = false;

    /** The dropdown lists of the play-script window: they are shared with the
        open option panel, which is painted after this frame's draw, so the
        labels outlive the pass that queued it without being copied into it. */
    std::shared_ptr<const std::vector<std::string>> script_library_options;

    std::shared_ptr<const std::vector<std::string>> script_teleport_options;

    /** Whether the teleport list was built for this opening of the window; the
        room map cannot change while the room exists. */
    bool script_teleport_built = false;

    /** The script's own stage image and cast. The background never fades, so a
        line change cannot show the fill behind it, and the cast is carried
        between frames so only an actor that really changed moves or fades. */
    stage_image script_background;

    std::string script_background_src;

    std::array<play_script_actor, net::max_script_actors> script_actors{};

    /** Whether the playback's stage is still on screen and has to be dropped
        before the room's own stage takes the frame again. */
    bool script_stage_live = false;

    bool script_was_active = false;

    /** The character card images of the character panel, by player id. */
    std::unordered_map<std::uint32_t, stage_image> portraits;

    fade history{0.0f, 0.0f, 5.0f};
    fade characters{0.0f, 0.0f, 8.0f};
    fade server{0.0f, 0.0f, 8.0f};
    fade admin{0.0f, 0.0f, 8.0f};
    fade admin_login{0.0f, 0.0f, 8.0f};
    fade kick{0.0f, 0.0f, 8.0f};
    fade bots{0.0f, 0.0f, 8.0f};
    fade bots_add{0.0f, 0.0f, 8.0f};
    fade broadcast{0.0f, 0.0f, 8.0f};
    fade script{0.0f, 0.0f, 8.0f};
    fade script_add{0.0f, 0.0f, 8.0f};
    fade script_delete{0.0f, 0.0f, 8.0f};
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

    /** The expressive delivery the local player's next line asks from the
        online speech model, kept for the room like the typed text that
        outlives one utterance. */
    data::tts_tone tone = data::tts_tone::Default;

    /** The typed chat line, the typed admin password, the typed broadcast and
        the notice text. */
    std::string chat;

    std::string admin_password;
    std::string broadcast_text;
    std::string moderation_notice_text;

    /** The dialog and menu labels, rebuilt into reused buffers every frame. */
    std::string expression_label;

    std::string tone_label;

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

    /** Entry blocks and heights of the history pass, measured once and reused
        by the draw pass instead of measuring every entry twice or per frame. */
    history_layout_view history_layout;

    /** The history utterance this machine plays, so every utterance's button
        reads Stop while its clip sounds; zero while no history voice plays. */
    std::uint32_t history_voice_utterance = 0;

    /** The bots window: the bot whose conversation is shown, whether an add
        still waits for the room's answer, and the denial text still shown. */
    std::uint32_t bots_selected = 0;

    bool bots_add_pending = false;
    net::bot_add_reason bots_denial = net::bot_add_reason::None;
    std::unordered_map<std::uint32_t, bot_window_view> bots_views;
};

} // namespace manotete::game::ui
