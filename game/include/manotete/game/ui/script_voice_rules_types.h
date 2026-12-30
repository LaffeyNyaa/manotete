#ifndef MANO_GAME_UI_SCRIPT_VOICE_RULES_TYPES_H
#define MANO_GAME_UI_SCRIPT_VOICE_RULES_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"

typedef struct mano_game mano_game_t;

typedef struct mano_character mano_character_t;

typedef struct mano_script_document mano_script_document_t;

typedef struct mano_script_line mano_script_line_t;

typedef struct mano_script_voice_line_target mano_script_voice_line_target_t;

/// The two preconditions a dialogue line must meet before it can produce a
/// voice.
typedef struct mano_script_voice_rule_flags {
    bool has_voice;
    bool speaker_has_sample;
} mano_script_voice_rule_flags_t;

/// How one line reaches the synthesizer: the language to synthesize in and,
/// when the speaker is configured for another language than the text itself
/// suggests, the translation target and the matching glossary terms.
typedef struct mano_script_voice_speech_plan {
    char *language;
    char *target_language;
    mano_glossary_term_t *terms;
    size_t term_count;
    size_t term_capacity;
} mano_script_voice_speech_plan_t;

#endif // MANO_GAME_UI_SCRIPT_VOICE_RULES_TYPES_H
