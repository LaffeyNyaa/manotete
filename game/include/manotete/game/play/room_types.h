#ifndef MANO_GAME_PLAY_ROOM_TYPES_H
#define MANO_GAME_PLAY_ROOM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"

/// How long the item card a Show or a received Give raises stays on screen.
#define MANO_PLAY_ITEM_SHOW_DURATION_MS 4000ULL

/// Most lines the history panel retains.
#define MANO_PLAY_HISTORY_LIMIT 500U

/// Most notices waiting to be drained by the play screen.
#define MANO_PLAY_NOTICE_QUEUE_LIMIT 64U

/// One UTF-8 text or a list of them, owned by the containing room.
typedef struct mano_play_text_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_play_text_list_t;

/// The committed item definitions the room holds. Shared with the network
/// server state that stores and syncs the same definitions.
typedef struct mano_item_definition_list {
    mano_item_definition_t *items;
    size_t count;
    size_t capacity;
} mano_item_definition_list_t;

/// One size value or a list of them.
typedef struct mano_play_size_list {
    size_t *items;
    size_t count;
    size_t capacity;
} mano_play_size_list_t;

/// One uint32 value or a list of them.
typedef struct mano_play_uint32_list {
    uint32_t *items;
    size_t count;
    size_t capacity;
} mano_play_uint32_list_t;

/// One loaded character the room displays for a player.
typedef struct mano_play_character {
    char *id;
    char *name;
    uint8_t color[3];
    mano_gender_kind_t gender;

    /// Legacy character-level framing, kept only as the fallback a character
    /// with no expression at all can read.
    bool humanoid;

    mano_tts_language_t speech_language;
    mano_expression_list_t expressions;
    mano_story_term_list_t terms;
    mano_preset_list_t presets;
    char *voice_rel;
    char *fish_audio_voice;
    char *voice;
    bool loaded;
} mano_play_character_t;

/// One music track of the room's map.
typedef struct mano_play_music {
    char *id;
    char *name;

    /// Kept so a path that was unpublished at load time can be resolved once
    /// its resource arrives.
    char *rel;

    char *path;
    float gain;
    bool global;
} mano_play_music_t;

typedef struct mano_play_music_list {
    mano_play_music_t *items;
    size_t count;
    size_t capacity;
} mano_play_music_list_t;

/// One scene of the room's map.
typedef struct mano_play_scene {
    char *name;
    char *image;
    float position[3];
    float yaw;
    bool indoor_echo;
    mano_scene_index_list_t adjacent;
    char *music_id;
} mano_play_scene_t;

typedef struct mano_play_scene_list {
    mano_play_scene_t *items;
    size_t count;
    size_t capacity;
} mano_play_scene_list_t;

/// The map the room plays in, with its resolved asset paths.
typedef struct mano_play_map {
    char *id;
    char *name;
    char *thumbnail;
    bool has_spawn_scene;
    int spawn_scene;
    mano_play_scene_list_t scenes;
    mano_play_music_list_t musics;
} mano_play_map_t;

/// One player in the room, with its standing animation state.
typedef struct mano_play_player {
    mano_message_player_t info;
    struct mano_play_character character;
    float alpha;
    float target_alpha;
    float x;
    float target_x;
    float x_velocity;
    float expression_fade;
    bool has_previous_expression;
    uint32_t previous_expression;
} mano_play_player_t;

typedef struct mano_play_player_list {
    mano_play_player_t *items;
    size_t count;
    size_t capacity;
} mano_play_player_list_t;

/// An already-localized notice for the top of the screen.
typedef struct mano_play_notice {
    uint64_t generation;
    char *text;
} mano_play_notice_t;

typedef struct mano_play_notice_list {
    mano_play_notice_t *items;
    size_t count;
    size_t capacity;
} mano_play_notice_list_t;

/// One utterance retained in the history panel. `bot` marks a computer
/// player's line so the panel can annotate it for people; the utterance text
/// itself stays untouched, because bots also read these lines as context.
typedef struct mano_play_history_line {
    /// Monotonic identity, so the panel can tell which line its voice button
    /// belongs to even after the oldest lines were trimmed.
    uint64_t id;

    uint32_t speaker;
    char *name;
    uint8_t color[3];
    char *text;
    bool bot;

    /// Whether a voice was synthesized for this line.
    bool voiced;

    /// Whether that voice came from a character preset.
    bool preset_voiced;

    /// The utterances the synthesized voice produced, in speaking order.
    mano_play_uint32_list_t utterances;

    /// The bare text of each utterance, aligned with `utterances`.
    mano_play_text_list_t utterance_texts;

    /// Marks an utterance heard from a scene other than the local one.
    bool distant;
} mano_play_history_line_t;

typedef struct mano_play_history_line_list {
    mano_play_history_line_t *items;
    size_t count;
    size_t capacity;
} mano_play_history_line_list_t;

/// The standing group whose sprites stay on screen, frozen when somebody
/// speaks.
typedef struct mano_play_shown {
    bool active;
    uint32_t anchor;
    bool has_scene;
    int32_t scene;
    bool has_self_scene;
    int32_t self_scene;
} mano_play_shown_t;

typedef struct mano_play_voice_status {
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
    mano_voice_status_phase_t phase;
} mano_play_voice_status_t;

/// One character the running script stands on stage.
typedef struct mano_play_script_actor {
    char *sprite;
    uint32_t position;
    bool humanoid;
} mano_play_script_actor_t;

typedef struct mano_play_script_actor_list {
    mano_play_script_actor_t *items;
    size_t count;
    size_t capacity;
} mano_play_script_actor_list_t;

/// The staged line of a running script.
typedef struct mano_play_script_line {
    char *background;
    char *name;
    uint8_t color[3];
    char *text;
    uint32_t line;
    uint32_t total_lines;
    uint32_t utterance;
    bool voiced;
    bool preset_voiced;

    /// Whether the line's voice carries the script's stored indoor-echo
    /// snapshot, resolved by the host.
    bool echo;

    mano_play_script_actor_list_t actors;
} mano_play_script_line_t;

/// The script playback the room runs, if any. While `active`, the play screen
/// hides every control and draws the staged line instead of the players.
typedef struct mano_play_script_stage {
    bool active;
    char *name;
    uint32_t total_lines;
    struct mano_play_script_line line;
    uint64_t line_generation;
} mano_play_script_stage_t;

/// The temporary item card a Show or a received Give raises.
typedef struct mano_play_item_show {
    bool active;
    uint32_t item_id;
    uint32_t actor;
    char *item_name;
    char *item_description;
    char *actor_name;
    bool has_image;
    uint8_t image_hash[MANO_HASH_SIZE];
    uint32_t image_size;
    uint64_t start_ticks;
} mano_play_item_show_t;

/// The two member lists a room snapshot differs across: who stood in the room
/// before, and who stands in it now.
typedef struct mano_play_room_member_lists {
    const mano_play_player_t *previous;
    size_t previous_count;
    const mano_play_player_t *updated;
    size_t updated_count;
} mano_play_room_member_lists_t;

/// Every piece of room state the play screen draws, independent of how the
/// room is fed: a live network session or a recording playback. Text and list
/// members are owned by the room and released by `mano_play_room_destroy`.
typedef struct mano_play_room {
    char *room_name;
    char *map_id;
    char *map_name;
    uint32_t capacity;
    uint32_t self_id;
    bool observer;

    /// Host-authoritative global playlist ordinal, shared by live and replay
    /// rooms so both resolve the same track.
    uint32_t global_music_index;

    bool voice_synthesis;
    bool voice_translation;
    bool voice_online;
    bool voice_fish;
    bool voice_tone;
    bool admin_logged;

    /// The scene the listener is in when the local player has no player entry,
    /// which is the case while watching a recording.
    bool has_listener_scene;

    int32_t listener_scene;

    mano_play_player_list_t players;
    struct mano_play_map map;
    bool map_loaded;
    mano_play_history_line_list_t history;
    mano_item_definition_list_t items;
    struct mano_play_item_show item_display;
    uint64_t item_display_generation;

    /// The identity the next appended history line takes, so trimming the
    /// oldest line never makes two lines share one.
    uint64_t history_next_id;

    /// Bumped on every history mutation so the panel can skip hashing and
    /// measuring lines while nothing changed.
    uint64_t history_revision;

    /// The revision the next history mutation takes.
    uint64_t next_history_revision;

    mano_play_notice_list_t notices;
    uint64_t notice_generation;

    char *dialog_speaker_name;
    uint8_t dialog_color[3];
    char *dialog_text;
    uint32_t dialog_generation;
    bool dialog_active;
    bool dialog_voice;
    bool dialog_bot;
    bool dialog_preset_voiced;

    struct mano_play_voice_status voice_status;
    struct mano_play_shown shown;
    struct mano_play_script_stage script;
    uint64_t cooldown_until[MANO_MAX_SCENES];
    char *moderation_notice;
    uint64_t moderation_notice_ticks;
} mano_play_room_t;

#endif // MANO_GAME_PLAY_ROOM_TYPES_H
