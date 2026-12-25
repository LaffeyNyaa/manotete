#ifndef MANOTETE_GAME_PLAY_ROOM_H
#define MANOTETE_GAME_PLAY_ROOM_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"

namespace manotete::game::play {
struct expression {
    std::string name;
    std::string rel;
    std::string path;

    /// Whether this sprite is a whole picture rather than a humanoid bust.
    bool non_humanoid = false;
};

struct preset {
    std::string name;
    std::string text;
    std::string voice_rel;
    std::string voice;
};

struct character {
    std::string id;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    data::gender_kind gender = data::gender_kind::Female;

    /// Legacy character-level framing, kept only as the fallback a character
    /// with no expression at all can read; the expression's own flag decides
    /// the framing everywhere else.
    bool humanoid = true;

    data::tts_language speech_language = data::tts_language::Original;
    std::vector<expression> expressions;
    std::vector<data::term> terms;
    std::vector<preset> presets;
    std::string voice_rel;
    std::string fish_audio_voice;
    std::string voice;
    bool loaded = false;
};

struct music {
    std::string id;
    std::string name;

    /// Kept so a path that was still unpublished at load time can be resolved
    /// once its resource arrives; `path` alone cannot be retried.
    std::string rel;

    std::string path;
    float gain = 1.0F;
    bool global = false;
};

struct scene {
    std::string name;
    std::string image;
    std::array<float, 3> position{};
    float yaw = 0.0F;
    bool indoor_echo = false;
    std::vector<int> adjacent;
    std::string music_id;
};

struct map {
    std::string id;
    std::string name;
    std::string thumbnail;

    /// The scene a player enters at; empty when the map has no scene.
    std::optional<int> spawn_scene = 0;

    std::vector<scene> scenes;
    std::vector<music> musics;
};

struct player {
    net::message_player info{};
    struct character character;
    float alpha = 0.0F;
    float target_alpha = 0.0F;
    float x = 0.0F;
    float target_x = 0.0F;
    float x_velocity = 0.0F;
    float expression_fade = 0.0F;
    std::optional<std::uint32_t> previous_expression;
};

/// An already-localized notice for the top of the screen.
struct notice {
    std::uint64_t generation = 0;
    std::string text;
};

/// One utterance retained in the history panel. `bot` marks a computer
/// player's line so the panel can annotate it for people; the utterance text
/// itself stays untouched, because bots also read these lines as context.
struct history_line {
    /// Monotonic identity, so the panel can tell which line its voice button
    /// belongs to even after the oldest lines were trimmed.
    std::uint64_t id = 0;

    std::uint32_t speaker = 0;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::string text;
    bool bot = false;

    /// Whether a voice was synthesized for this line; a restored history line
    /// carries the flag but no utterance ids.
    bool voiced = false;

    /// Whether that voice came from a character preset, which carries no
    /// AI-generated annotation.
    bool preset_voiced = false;

    /// The utterances the synthesized voice produced, in speaking order.
    std::vector<std::uint32_t> utterances;

    /// The bare text of each utterance, aligned with `utterances`, so the panel
    /// can put one voice button beside every utterance of a merged line; a
    /// restored line carries no ids and therefore no pieces either.
    std::vector<std::string> utterance_texts;

    /// Marks an utterance heard from a scene other than the local one.
    bool distant = false;
};

/// The standing group whose sprites stay on screen, frozen when somebody
/// speaks.
struct shown {
    bool active = false;

    /// The group identity of the speaker at the moment of the speech.
    std::uint32_t anchor = 0;

    /// The scene the speaker stood in at the moment of the speech.
    std::optional<std::int32_t> scene;

    /// The local scene the display was latched for.
    std::optional<std::int32_t> self_scene;
};

struct voice_status {
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    net::voice_status_phase phase = net::voice_status_phase::Clear;
};

/// One character the running script stands on stage. The sprite is already a
/// path this machine holds, resolved by the host, so the play screen draws it
/// with the same image loader as a player's sprite. `humanoid` is the framing
/// of the staged expression, derived by the host from that expression's own
/// flag.
struct script_actor {
    std::string sprite;
    std::uint32_t position = 1;
    bool humanoid = true;
};

/// The staged line of a running script: the play screen shows its background
/// and cast instead of the players, and writes the text into the dialog.
struct script_line {
    std::string background;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::string text;
    std::uint32_t line = 0;
    std::uint32_t total_lines = 0;
    std::uint32_t utterance = 0;
    bool voiced = false;
    bool preset_voiced = false;

    /// Whether the line's voice carries the indoor echo of the map scene the
    /// script entry binds, resolved by the host; the listener's own scene
    /// never decides it.
    bool echo = false;

    std::vector<script_actor> actors;
};

/// The script playback the room runs, if any. While `active`, the play screen
/// hides every control and draws the staged line instead of the players.
struct script_stage {
    bool active = false;
    std::string name;
    std::uint32_t total_lines = 0;
    struct script_line line;

    /// Bumped when a new line arrives so the dialog restarts its reveal.
    std::uint64_t line_generation = 0;
};

/// How long the item card a Show or a received Give raises stays on screen
/// before it fades out.
inline constexpr std::uint64_t item_show_duration_ms = 4000;

/// The temporary item card a Show or a received Give raises: the item's own
/// name, description and image plus the moment it appeared, so the play screen
/// fades and slides it without a clock of its own.
struct item_show {
    bool active = false;
    std::uint32_t item_id = 0;
    std::uint32_t actor = 0;
    std::string item_name;
    std::string item_description;
    std::string actor_name;
    bool has_image = false;
    std::array<std::uint8_t, item::hash_size> image_hash{};
    std::uint32_t image_size = 0;
    std::uint64_t start_ticks = 0;
};

/// Whether `member` counts as a member of the room, which decides every player
/// list and the room's people count: a peer becomes one by entering character
/// selection, while the presence a room-owned unplayed role keeps in the map
/// never does.
bool listed(const player &member);

/// Whether one presence takes part in standing at all: a presence that is not
/// on the stage stands nowhere, and an observer is invisible to everybody, so
/// nobody may group with it and it can never hold a group together.
[[nodiscard]] bool standing_counts(const net::message_player &presence);

/// The standing group one presence belongs to: the group anchor its stand
/// pointer carries, or its own id when it anchors the group or stands alone.
/// Standing only describes who is placed together, so the anchor is a data
/// detail with no authority over the other members.
[[nodiscard]] std::uint32_t
standing_anchor(const net::message_player &presence);

/// How many presences of `room` stand with `anchor` in `scene`.
[[nodiscard]] std::size_t
standing_group_size(std::span<const net::message_player> room,
                    std::uint32_t anchor, std::int32_t scene);

/// The anchor `moving` adopts to stand with `target`, or zero when the join is
/// refused. A group holds presences of one scene only, and it is capped, so a
/// fourth join is refused instead of silently crowding the stage; a mover
/// already standing with the target keeps the group it is in.
[[nodiscard]] std::uint32_t
standing_join_anchor(std::span<const net::message_player> room,
                     const net::message_player &moving,
                     const net::message_player &target, std::size_t limit);

/// The id the companions of `departing` adopt once it leaves, or zero when its
/// departure scatters nobody. A group keeps standing together when any member
/// leaves it, so the members a departing anchor held are re-keyed onto the
/// lowest id among them rather than released to singletons.
[[nodiscard]] std::uint32_t
standing_leave_anchor(std::span<const net::message_player> room,
                      const net::message_player &departing);

/// The group pointer a remaining member carries once `adopt` takes over the
/// group its anchor left: the new anchor for a follower, and cleared for the
/// member that anchors the group itself, which is how the room writes a
/// presence standing on its own.
[[nodiscard]] std::uint32_t
standing_adopted(const net::message_player &companion, std::uint32_t adopt);

/// Every piece of room state the play screen draws, independent of how the
/// room is fed: a live network session or a recording playback.
struct room_member_lists {
    std::span<const player> previous;
    std::span<const player> updated;
};

struct room {
    std::string room_name;
    std::string map_id;
    std::string map_name;
    std::uint32_t capacity = 0;
    std::uint32_t self_id = 0;

    bool observer = false;

    /// Host-authoritative global playlist ordinal, shared by live and replay
    /// rooms so both resolve the same track.
    std::uint32_t global_music_index = net::no_music_index;

    bool voice_synthesis = false;
    bool voice_translation = false;

    /// Whether an enabled speech stage is served online, and whether that
    /// service is Fish: Fish characters may synthesize from a reference id
    /// without an imported sample, which decides whether an utterance gets a
    /// voice at all.
    bool voice_online = false;

    bool voice_fish = false;

    /// Whether the served speech model accepts a tone prompt, so the dialog can
    /// offer the tone switch.
    bool voice_tone = false;

    bool admin_logged = false;

    /// The scene the listener is in when the local player has no player entry,
    /// which is the case while watching a recording.
    std::optional<std::int32_t> listener_scene;

    std::vector<player> players;
    struct map map;
    bool map_loaded = false;
    std::vector<history_line> history;

    /// The committed items the room holds, as the server last sent them, and
    /// the temporary card a Show or a received Give raises.
    std::vector<item::definition> items;

    struct item_show item_display;
    std::uint64_t item_display_generation = 0;

    /// The identity the next appended history line takes, so trimming the
    /// oldest line never makes two lines share one.
    std::uint64_t history_next_id = 1;

    /// Bumped on every history mutation so the panel can skip hashing and
    /// measuring lines while nothing changed; it is local to this machine.
    std::uint64_t history_revision = 0;

    /// The revision the next history mutation takes. A caller that rebuilds a
    /// room carries this over, so the rebuilt room never repeats a revision the
    /// history panel already holds a layout for; a room left at zero seeds
    /// itself from the clock.
    std::uint64_t next_history_revision = 0;

    /// The play screen drains these in order and the queue stays tiny, so it
    /// is a vector, not a deque: a deque allocates its debug proxies when
    /// moved, which would make the room's implicit move throw.
    std::vector<notice> notices;

    std::uint64_t notice_generation = 0;

    std::string dialog_speaker_name;
    std::array<std::uint8_t, 3> dialog_color{};
    std::string dialog_text;
    std::uint32_t dialog_generation = 0;
    bool dialog_active = false;
    bool dialog_voice = false;

    bool dialog_bot = false;

    /// Whether the utterance's voice came from a character preset instead of
    /// speech synthesis.
    bool dialog_preset_voiced = false;

    struct voice_status voice_status;
    struct shown shown;
    struct script_stage script;
    std::array<std::uint64_t, net::max_scenes> cooldown_until{};
    std::string moderation_notice;
    std::uint64_t moderation_notice_ticks = 0;

    player *player_by_id(std::uint32_t id);
    [[nodiscard]] const player *player_by_id(std::uint32_t id) const;
    player *self();
    [[nodiscard]] const player *self() const;

    /// The scene the local listener is in; empty while it has none.
    [[nodiscard]] std::optional<std::int32_t> current_scene() const;

    /// How many real people the room holds: everybody who joined, whether
    /// playing, watching or still choosing. The room-owned presence of an
    /// unplayed role is not a person, so it never pads this count.
    [[nodiscard]] std::uint32_t people_count() const;

    /// Resolves a scene image, empty for an invalid scene. The view aliases
    /// the room's own map, so it ends when that map is reloaded or the room is
    /// replaced.
    [[nodiscard]] std::string_view
    scene_image(std::optional<int> scene_index) const;

    /// The standing group a member belongs to: the anchor its stand pointer
    /// carries, or the member itself when it anchors the group.
    [[nodiscard]] static std::uint32_t group_key(const player &member);

    [[nodiscard]] static bool same_group(const player &first,
                                         const player &second);

    [[nodiscard]] std::size_t group_size(std::uint32_t key) const;
    [[nodiscard]] std::uint32_t cooldown_remaining(std::uint64_t now_ms) const;

    // Room state transitions and presentation updates.
    static void push_notice(room &target, std::string text);

    static void presence_notice(room &target, const net::message_player &info,
                                std::string_view key, bool character);

    static void speech_notice(room &target, std::string_view name,
                              std::string_view text);

    static void emit_room_notices(room &target,
                                  const room_member_lists &members,
                                  std::optional<std::int32_t> local_scene);

    static std::vector<player>
    apply_room_state(room &target, const net::message_room_state &state,
                     bool playing);

    static void handle_chat(room &target, std::uint32_t speaker,
                            std::string_view text, std::uint32_t utterance = 0,
                            bool preset_voiced = false);

    static void handle_broadcast(room &target, std::string_view text);

    /// Shows a speakerless system line in the dialog and the history, without
    /// a speaker name and without merging into the line before it.
    /// @throws std::bad_alloc when allocating the stored text.
    static void push_system_line(room &target, std::string_view text);

    /// Replaces the committed item list the room draws.
    /// @throws std::bad_alloc when moving the list fails.
    static void apply_item_list(room &target,
                                std::vector<item::definition> items);

    /// Drops one item the server deleted from the room's list.
    static void apply_item_delete(room &target, std::uint32_t id);

    /// Turns one authoritative action outcome into a speakerless system line
    /// and, for a Show or a received Give, the temporary item card. An event
    /// from another scene never reaches the local listener.
    /// @throws std::bad_alloc when formatting or allocating text fails.
    static void handle_item_event(room &target,
                                  const item::action_event &event);

    /// How far through its lifetime the current item card is, in [0, 1].
    [[nodiscard]] static float item_show_progress(const room &target,
                                                  std::uint64_t now_ms);

    /// The indices of the room's items the given player holds, matching a
    /// Player location by the UUID when known and by the nickname and
    /// character otherwise, and a UniqueRole location by the played character.
    /// @throws std::bad_alloc when the result vector grows.
    [[nodiscard]] std::vector<std::size_t>
    held_items(std::uint32_t player_id, std::string_view player_uuid) const;

    static void apply_script_state(room &target, bool active,
                                   std::string_view name,
                                   std::uint32_t total_lines);

    static void apply_script_line(room &target, const script_line &line);

    static void restore_history(room &target,
                                const net::message_history_line *lines,
                                std::size_t count);

    static void update_sprite_targets(room &target);
    static void update_animations(room &target, float delta);

    static void append_history(room &target, const player &speaker,
                               std::string_view text, bool distant,
                               std::uint32_t utterance, bool preset_voiced);
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_ROOM_H
