#ifndef MANO_GAME_UI_SCRIPT_VOICE_RULES_H
#define MANO_GAME_UI_SCRIPT_VOICE_RULES_H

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

/// Releases the strings and terms owned by `plan`.
void mano_script_voice_speech_plan_destroy(
    mano_script_voice_speech_plan_t *plan);

/// @return True when the line can produce a voice; `spoken_text` must contain
/// at least one non-whitespace byte.
bool mano_script_voice_line_generatable(mano_script_voice_rule_flags_t flags,
                                        const char *spoken_text,
                                        size_t spoken_text_size);

/// @return The script index the editor currently works on, falling back to the
/// editor's own index while no view is open.
size_t mano_script_voice_current_script(const mano_game_t *game);

/// @return The script the editor works on, or NULL when there is none.
const mano_script_document_t *
mano_script_voice_active_script(const mano_game_t *game);

/// @return The character that speaks `line`, or NULL when missing.
const mano_character_t *
mano_script_voice_speaker_character(const mano_game_t *game,
                                    const mano_script_line_t *line);

/// @return True when `line` can produce a voice with the current settings.
bool mano_script_voice_line_can_generate(const mano_game_t *game,
                                         const mano_script_line_t *line);

/// @return OK and the speech plan for `text` spoken by `speaker`.
mano_status_t
mano_script_voice_plan_speech(const mano_character_t *speaker, const char *text,
                              size_t text_size,
                              mano_script_voice_speech_plan_t *out);

/// @return True when one addressed line can produce a voice.
bool mano_script_voice_generatable(const mano_game_t *game,
                                   mano_script_voice_line_target_t target);

/// @return True when the current script holds at least one generatable line.
bool mano_script_voice_any_generatable(const mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_VOICE_RULES_H
