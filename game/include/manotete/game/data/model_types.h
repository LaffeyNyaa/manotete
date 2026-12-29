#ifndef MANO_GAME_DATA_MODEL_TYPES_H
#define MANO_GAME_DATA_MODEL_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Largest stored entity name, in UTF-8 bytes; the id shares the same limit.
#define MANO_NAME_CAPACITY 64U

/// Largest stored id, in UTF-8 bytes; a stored entity's id is its display name.
#define MANO_ID_CAPACITY MANO_NAME_CAPACITY

/// Largest stored asset path, in UTF-8 bytes.
#define MANO_PATH_CAPACITY 512U

/// Most translation terms one character keeps.
#define MANO_TERM_CAPACITY 32U

/// Most canned presets one character keeps.
#define MANO_MAX_PRESETS 16U

/// Largest preset name, in UTF-8 bytes.
#define MANO_PRESET_NAME_CAPACITY 32U

/// Largest preset speech text, in UTF-8 bytes.
#define MANO_PRESET_TEXT_CAPACITY 511U

/// Vertical distance in metres covered by one storey of a map.
#define MANO_FLOOR_HEIGHT 3.0F

/// The integer every stored or sent form carries for a missing spawn scene; in
/// memory the model keeps a separate presence flag instead.
#define MANO_NO_SPAWN_SCENE_VALUE (-1)

/// Gender a character profile declares.
typedef enum mano_gender_kind {
    MANO_GENDER_MALE = 0,
    MANO_GENDER_FEMALE,
    MANO_GENDER_OTHER,
} mano_gender_kind_t;

/// Target language for speech synthesis of an utterance.
typedef enum mano_tts_language {
    MANO_TTS_LANGUAGE_ORIGINAL = 0,
    MANO_TTS_LANGUAGE_ZH,
    MANO_TTS_LANGUAGE_EN,
    MANO_TTS_LANGUAGE_DE,
    MANO_TTS_LANGUAGE_IT,
    MANO_TTS_LANGUAGE_PT,
    MANO_TTS_LANGUAGE_ES,
    MANO_TTS_LANGUAGE_JA,
    MANO_TTS_LANGUAGE_KO,
    MANO_TTS_LANGUAGE_FR,
    MANO_TTS_LANGUAGE_RU,
    MANO_TTS_LANGUAGE_COUNT,
} mano_tts_language_t;

/// One expression entry: the name a line or menu asks for and the sprite file
/// it shows, relative to the character's folder. Both texts are NUL-terminated
/// blocks the entry owns, NULL when empty.
typedef struct mano_expression {
    char *name;
    char *sprite;

    /// Whether this sprite is a whole picture rather than a humanoid bust.
    bool non_humanoid;
} mano_expression_t;

/// A single translation term applied before speech synthesis. Both texts are
/// NUL-terminated blocks the term owns, NULL when empty.
typedef struct mano_story_term {
    char *source;
    char *target;
} mano_story_term_t;

/// One canned utterance a player can send from the play screen: a short name
/// the menu lists, the speech content it sends and an optional recorded voice
/// played instead of synthesized speech. Every text is NUL-terminated and
/// owned, NULL when empty.
typedef struct mano_preset {
    char *name;
    char *text;
    char *voice;
} mano_preset_t;

/// One music track a map references. Every text is NUL-terminated and owned,
/// NULL when empty.
typedef struct mano_music_track {
    char *id;
    char *name;
    char *rel;
    float gain;
    bool global;
} mano_music_track_t;

/// Where a new scene stands. A struct because four floats in a row compile in
/// any order.
typedef struct mano_scene_placement {
    float position[3];
    float yaw;
} mano_scene_placement_t;

/// What one fixed-point decimal text renders: the value and how many fraction
/// digits it gets.
typedef struct mano_fixed_text_spec {
    double value;
    size_t digits;
} mano_fixed_text_spec_t;

/// One folder's old and new path prefix, both borrowed for the call. The two
/// texts travel together: a transposed pair matches nothing and silently leaves
/// every stored path pointing at the folder the rename was supposed to move
/// away from.
typedef struct mano_path_prefix_pair {
    const char *from;
    size_t from_size;
    const char *to;
    size_t to_size;
} mano_path_prefix_pair_t;

/// One scene addressed through the store: which map, and which scene of it. A
/// struct because two indices in a row compile even when swapped.
typedef struct mano_map_scene_ref {
    size_t map;
    size_t scene;
} mano_map_scene_ref_t;

/// One stored id rename, old id then new id. A struct because two strings in a
/// row compile even when swapped; both are NUL-terminated blocks the pair owns,
/// NULL when empty.
typedef struct mano_id_pair {
    char *from;
    char *to;
} mano_id_pair_t;

/// The expressions one character keeps, in menu order.
typedef struct mano_expression_list {
    mano_expression_t *items;
    size_t count;
    size_t capacity;
} mano_expression_list_t;

/// The translation terms one character keeps, applied in list order.
typedef struct mano_story_term_list {
    mano_story_term_t *items;
    size_t count;
    size_t capacity;
} mano_story_term_list_t;

/// The canned presets one character keeps, in menu order.
typedef struct mano_preset_list {
    mano_preset_t *items;
    size_t count;
    size_t capacity;
} mano_preset_list_t;

/// The neighbouring scene indices one scene names, as stored in the map
/// document.
typedef struct mano_scene_index_list {
    int *items;
    size_t count;
    size_t capacity;
} mano_scene_index_list_t;

/// One scene of a map. The text members are NUL-terminated blocks the scene
/// owns, NULL when empty; release the scene with
/// `mano_scene_destroy`.
typedef struct mano_scene {
    char *name;
    char *image;
    float position[3];
    float yaw;

    /// Whether voices spoken inside this scene carry a short indoor echo.
    bool indoor_echo;

    mano_scene_index_list_t adjacent;
    char *music_id;
} mano_scene_t;

/// The scenes one map keeps, addressed by index.
typedef struct mano_scene_list {
    mano_scene_t *items;
    size_t count;
    size_t capacity;
} mano_scene_list_t;

/// The music tracks one map keeps, addressed by index.
typedef struct mano_music_track_list {
    mano_music_track_t *items;
    size_t count;
    size_t capacity;
} mano_music_track_list_t;

/// One stored character. The text members are NUL-terminated blocks the
/// character owns, NULL when empty; release the character with
/// `mano_character_destroy`.
typedef struct mano_character {
    char *id;
    char *name;
    uint8_t color[3];
    mano_gender_kind_t gender;

    /// Legacy character-level framing, kept only until the stages switch to the
    /// per-expression flag; `expression::non_humanoid` is authoritative.
    bool humanoid;

    mano_tts_language_t speech_language;
    char *voice;
    char *fish_audio_voice;

    /// The persona text an online model reads when it plays this character.
    char *persona;

    mano_expression_list_t expressions;
    mano_story_term_list_t terms;
    mano_preset_list_t presets;
} mano_character_t;

/// One stored map. The text members are NUL-terminated blocks the map owns,
/// NULL when empty; release the map with `mano_map_destroy`.
typedef struct mano_map {
    char *id;
    char *name;
    char *thumbnail;

    /// The scene a player enters at; `has_spawn_scene` is false when the map
    /// has no scene.
    bool has_spawn_scene;

    int spawn_scene;

    /// The world's standing setup the editor edits as free text; the bots'
    /// system prompts embed it like a persona.
    char *background;

    mano_scene_list_t scenes;
    mano_music_track_list_t musics;
} mano_map_t;

/// The distinct storeys one map stands on, snapped to whole storeys and in
/// ascending order; each value is a vertical position in metres.
typedef struct mano_floor_list {
    float *items;
    size_t count;
    size_t capacity;
} mano_floor_list_t;

#endif // MANO_GAME_DATA_MODEL_TYPES_H
