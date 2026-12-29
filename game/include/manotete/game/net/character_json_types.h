#ifndef MANO_GAME_NET_CHARACTER_JSON_TYPES_H
#define MANO_GAME_NET_CHARACTER_JSON_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/net/net_collections.h"

/// One expression a character.json lists, relative to the character's folder.
typedef struct mano_character_expression_json {
    char *name;
    char *sprite;
    bool has_non_humanoid;
    bool non_humanoid;
} mano_character_expression_json_t;

typedef struct mano_character_expression_json_list {
    mano_character_expression_json_t *items;
    size_t count;
    size_t capacity;
} mano_character_expression_json_list_t;

/// A color field with one present flag per channel.
typedef struct mano_character_color_json {
    uint8_t value[3];
    bool present[3];
} mano_character_color_json_t;

/// One canned preset entry of a character.json.
typedef struct mano_character_preset_json {
    char *text;
    char *name;
    char *voice;
} mano_character_preset_json_t;

typedef struct mano_character_preset_json_list {
    mano_character_preset_json_t *items;
    size_t count;
    size_t capacity;
} mano_character_preset_json_list_t;

/// The parts of a character.json the client's runtime load and a bot's sync
/// share; `has_*` flags distinguish an absent field from its default value.
typedef struct mano_character_json {
    char *name;
    bool has_color;
    mano_character_color_json_t color;
    bool has_gender;
    mano_gender_kind_t gender;
    bool has_humanoid;
    bool humanoid;
    bool has_speech_language;
    mano_tts_language_t speech_language;
    char *fish_audio_voice;
    char *voice;
    char *persona;
    mano_character_expression_json_list_t expressions;
    mano_character_preset_json_list_t presets;
    mano_story_term_list_t terms;
} mano_character_json_t;

/// Releases every owned text and list field of `parsed`.
void mano_character_json_destroy(mano_character_json_t *parsed);

#endif // MANO_GAME_NET_CHARACTER_JSON_TYPES_H
