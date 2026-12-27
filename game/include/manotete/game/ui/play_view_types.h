#ifndef MANOTETE_GAME_UI_PLAY_VIEW_TYPES_H
#define MANOTETE_GAME_UI_PLAY_VIEW_TYPES_H
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/play_layout.h"

namespace manotete::game::ui {
/// One texture the play stage draws and the size it decoded to, so an image
/// that did not change is not measured again.
struct stage_image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    float width = 0.0F;
    float height = 0.0F;
};

/// The staged actors of a running script, kept between frames and between
/// lines: an actor the next line still stages keeps its image, position and
/// opacity, so moving on to the next dialogue holds the stage still, and only
/// an image that really changed cross-fades.
struct play_script_actor {
    std::string sprite;
    stage_image image;

    /// The image a changing expression dissolves out of; empty once the
    /// cross-fade finished, so no stale texture can be drawn.
    std::optional<stage_image> previous;

    float expression_fade = 1.0F;
    float x = 0.5F;
    float target_x = 0.5F;
    float x_velocity = 0.0F;
    float alpha = 0.0F;
    float target_alpha = 0.0F;

    /// Framing carried on the line the host staged, so an expression switch can
    /// move the box; `previous_humanoid` belongs to the sprite dissolving out.
    bool humanoid = true;

    bool previous_humanoid = true;
};

/// One standing sprite frozen for the scene transition, with the position,
/// framing and opacity it had on the last frame before the switch.
struct play_sprite_snapshot {
    std::string path;
    float x = 0.5F;
    float alpha = 1.0F;
    bool humanoid = true;
};

/// The stage image and sprites of one frame, kept so a scene switch can fade
/// the outgoing frame out instead of cutting to black.
struct play_stage_snapshot {
    std::optional<int> scene;
    std::string background;
    std::vector<play_sprite_snapshot> sprites;
};

enum class play_scene_fade : std::uint8_t { None, In, Out };

/// The black mask the play stage fades in and out around a scene switch; it
/// only covers the background and sprites, never the interface.
struct play_scene_transition {
    play_scene_fade phase = play_scene_fade::None;
    float alpha = 0.0F;
    play_stage_snapshot outgoing;
};

/// Seconds a play option menu fades in and out, matched to the scene switch
/// mask so the options stay visible for the whole move transition.
inline constexpr float menu_fade_seconds = 0.35F;

inline constexpr float menu_fade_speed = 1.0F / menu_fade_seconds;

enum class menu_option_kind : std::uint8_t {
    None,
    Move,
    Stand,
    Expression,
    Tone,
    Preset,
    Teleport,
};

/// One row of a play option menu, owning its label so the row stays valid
/// after the scene or character data behind it changes mid-fade.
struct menu_option_row {
    std::string label;
    engine::ui::widget_id id = 0;
    menu_option_kind kind = menu_option_kind::None;
    bool enabled = true;
    std::uint32_t value = 0;

    /// Width the label measured when the row was captured, so the draw pass
    /// does not measure every row again.
    float text_width = 0.0F;
};

/// Opacity and measured widths of one play option menu pass.
struct option_row_layout {
    float opacity = 0.0F;
    float row_width = 0.0F;
    float label_width = 0.0F;
};

/// A top-screen notice; its row survives between frames so the stack glides
/// into its new places when an older notice leaves instead of snapping to
/// them.
struct play_notice {
    enum class phase : std::uint8_t { FadeIn, Hold, FadeOut, Done };

    std::string text;
    float alpha = 0.0F;
    float hold = 0.0F;

    /// Where the stack last placed the notice; empty until it is laid out for
    /// the first time, so a newcomer takes its slot instead of sliding down
    /// from the top of the screen.
    std::optional<float> y;

    phase current_phase = phase::FadeIn;
};

/// One conversation line the bots window keeps for one computer player,
/// copied from the session log so pruning the shared log cannot pull a line
/// out of the pane while it is on screen.
struct bot_view_entry {
    std::uint32_t ordinal = 0;
    net::bot_entry_kind kind = net::bot_entry_kind::Heard;
    std::string speaker;
    std::string text;
};

/// One conversation row laid out: which side its bubble sits on, the optional
/// speaker name above it, the text geometry the draw pass needs and the
/// ordinal whose appear age it animates with. Kept between frames so an idle
/// frame does not wrap every bubble again.
struct bot_row_layout {
    net::bot_entry_kind kind = net::bot_entry_kind::Situational;
    std::string name;
    std::string_view text;
    std::uint32_t ordinal = 0;
    float width = 0.0F;
    float text_height = 0.0F;
    float name_height = 0.0F;
    float height = 0.0F;

    /// The opacity the row still fades in with and how far below its place it
    /// still sits; settled rows read 1 and 0. Refreshed from the pane's appear
    /// ages each frame, so the cached layout never freezes the animation.
    float appear_alpha = 1.0F;

    float appear_slide = 0.0F;
};

/// The conversation pane of one computer player: the lines merged so far, how
/// many extra history pages the window revealed, whether the newest page
/// was already asked for while nothing had arrived, the scroll the pane
/// animates on, and the lines still playing their appear animation.
struct bot_window_view {
    std::vector<bot_view_entry> entries;
    int pages = 0;
    bool newest_requested = false;

    /// Counts the merges into `entries`, so the measured conversation rows
    /// know when their text pointers were invalidated.
    std::uint64_t entries_revision = 0;

    /// The measured conversation rows and the key they were built for; the
    /// key folds the entries revision, the shown page count, the bot's name,
    /// the pane width, the scale and the language.
    std::uint64_t layout_key = 0;

    std::vector<bot_row_layout> rows;

    bool layout_valid = false;

    /// The newest ordinal the pane showed last frame and the scroll range it
    /// had, so a line that arrives while the pane already sat at its bottom
    /// keeps the view pinned there instead of jumping off older history.
    std::uint32_t newest_seen = 0;

    float maximum_seen = 0.0F;

    /// The pane's logical scroll target, the offset the pane paints and the
    /// paint offset's velocity: the paint value follows the target on the
    /// stage's critically damped spring, so a wheel step glides there. All
    /// three stay per bot, so selecting another computer player resumes each
    /// conversation where it was left instead of bleeding one pane's scroll
    /// into another's.
    float scroll_target = 0.0F;

    float scroll_offset = 0.0F;
    float scroll_velocity = 0.0F;

    /// Seconds since each line still playing its appear animation first
    /// arrived, by ordinal. Only a line that arrived live while the window
    /// was watching its pane enters here, and the map drops each one once
    /// the animation finished, so history pages and already-seen ordinals
    /// never replay it and the map never grows with the conversation.
    std::unordered_map<std::uint32_t, float> appear;
};

/// Label widths of the play HUD buttons, measured once because the labels and
/// the font do not change while one room is shown.
struct hud_metrics {
    float back = 0.0F;
    float admin = 0.0F;
    std::array<float, 7> actions{};
    std::array<float, 2> pause{};

    /// Top of the action button stack the last HUD pass placed, or zero while
    /// it has not run yet, so a layer drawn before the HUD can stop above it.
    float actions_top = 0.0F;
};

/// Geometry and playback reading of the replay timeline row; bundled so a
/// pause width, fraction and duration cannot land in each other's slots.
struct replay_timeline_layout {
    rect row;
    rect bar;
    float pause_width = 0.0F;
    float fraction = 0.0F;
    double duration = 0.0;
};

/// Layout of the kick dialog's title, table columns and footer.
struct kick_modal_layout {
    modal_list_layout modal;
    std::size_t listed = 0;
    float rows_height = 0.0F;
    float top = 0.0F;
    rect list_box;
    rect head;
    rect footer;
    float content_width = 0.0F;
    float kick_width = 0.0F;
    std::array<float, 4> widths{};
};

/// One measured text block of a history line: a whole unvoiced line, or one
/// utterance that carries its voice control beside it. `text` is the bare body
/// and `notice` the AI annotation painted as its own small line beneath it, so
/// the two never share a font or colour. `text_height` is the body alone, which
/// is where the annotation starts, and `height` is the whole block including
/// the gap and the annotation, so the voice control centres on everything.
/// `offset` is the distance from the record's first block, so the draw pass
/// reuses the measurement instead of summing the heights again.
struct history_block {
    std::string text;
    std::string notice;
    float text_height = 0.0F;
    float height = 0.0F;
    float offset = 0.0F;
    std::uint32_t utterance = 0;
};

/// One measured history line, kept so a line already on screen is not wrapped
/// again; `source_hash` folds every field its blocks were built from, so a line
/// rewritten in place is rebuilt while untouched neighbours are reused.
struct history_layout_entry {
    std::uint64_t id = 0;
    std::uint64_t source_hash = 0;
    float entry_height = 0.0F;
    std::vector<history_block> blocks;
};

/// The measured history and the configuration it was wrapped for. The room's
/// history revision avoids hashing lines on idle frames, while language, width
/// and scale changes re-measure the whole list because they move the wrap and
/// the localized annotations.
struct history_layout_view {
    float width = 0.0F;
    float scale = 0.0F;
    std::string language;
    std::uint64_t revision = 0;
    std::vector<history_layout_entry> entries;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_VIEW_TYPES_H
