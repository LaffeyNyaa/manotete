#include "manotete/game/ui/script_voice_rules.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/text/language.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_voice.h"

static bool mano_script_voice_blank(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\f' || value == '\v';
}

static const mano_character_t *
mano_script_voice_find_character(const mano_character_list_t *characters,
                                 const char *id, size_t id_size) {
    if (characters == NULL || id == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < characters->count; ++i) {
        const mano_character_t *entry = characters->items + i;

        if (entry->id != NULL && strlen(entry->id) == id_size &&
            memcmp(entry->id, id, id_size) == 0) {
            return entry;
        }
    }

    return NULL;
}

static const char *mano_script_voice_speaker_of(const mano_script_line_t *line,
                                                size_t *size) {
    if (line->speaker != NULL && line->speaker[0] != '\0') {
        *size = strlen(line->speaker);
        return line->speaker;
    }

    if (line->actors.count == 0 || line->actors.items[0].character_id == NULL) {
        *size = 0;
        return "";
    }

    *size = strlen(line->actors.items[0].character_id);
    return line->actors.items[0].character_id;
}

void mano_script_voice_speech_plan_destroy(
    mano_script_voice_speech_plan_t *plan) {
    if (plan == NULL) {
        return;
    }

    free(plan->language);
    free(plan->target_language);

    for (size_t i = 0; i < plan->term_count; ++i) {
        free((void *)plan->terms[i].source);
        free((void *)plan->terms[i].target);
    }

    free(plan->terms);
    plan->language = NULL;
    plan->target_language = NULL;
    plan->terms = NULL;
    plan->term_count = 0;
    plan->term_capacity = 0;
}

bool mano_script_voice_line_generatable(mano_script_voice_rule_flags_t flags,
                                        const char *spoken_text,
                                        size_t spoken_text_size) {
    if (flags.has_voice || !flags.speaker_has_sample || spoken_text == NULL) {
        return false;
    }

    for (size_t i = 0; i < spoken_text_size; ++i) {
        if (!mano_script_voice_blank(spoken_text[i])) {
            return true;
        }
    }

    return false;
}

size_t mano_script_voice_current_script(const mano_game_t *game) {
    const mano_script_state_t *view = mano_game_script_view(game);

    if (view != NULL && mano_script_state_has_synced_script(view)) {
        return mano_script_state_synced_script_value(view);
    }

    return mano_game_script_editor_const(game)->script_index;
}

const mano_script_document_t *
mano_script_voice_active_script(const mano_game_t *game) {
    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    if (scripts == NULL) {
        return NULL;
    }

    const size_t index = mano_script_voice_current_script(game);
    return index < scripts->count ? scripts->items + index : NULL;
}

const mano_character_t *
mano_script_voice_speaker_character(const mano_game_t *game,
                                    const mano_script_line_t *line) {
    if (line == NULL || mano_game_data(game) == NULL) {
        return NULL;
    }

    size_t speaker_size = 0;
    const char *speaker = mano_script_voice_speaker_of(line, &speaker_size);

    // The script's own snapshot speaks first, so a device without the
    // character still synthesizes from the captured sample and terms.
    const mano_script_document_t *script =
        mano_script_voice_active_script(game);

    if (script != NULL) {
        const mano_character_t *captured = mano_script_voice_find_character(
            &script->snapshot.characters, speaker, speaker_size);

        if (captured != NULL) {
            return captured;
        }
    }

    return mano_script_voice_find_character(
        mano_store_characters(mano_game_data(game)), speaker, speaker_size);
}

bool mano_script_voice_line_can_generate(const mano_game_t *game,
                                         const mano_script_line_t *line) {
    if (line == NULL) {
        return false;
    }

    const mano_character_t *character =
        mano_script_voice_speaker_character(game, line);

    const mano_settings_t *settings = mano_game_settings_const(game);

    const bool speakable =
        character != NULL &&
        mano_asset_voice_source_available((mano_asset_voice_source_t){
            settings->online_tts_provider,
            settings->online_tts_provider != NULL
                ? strlen(settings->online_tts_provider)
                : 0,
            character->voice,
            character->voice != NULL ? strlen(character->voice) : 0,
            character->fish_audio_voice,
            character->fish_audio_voice != NULL
                ? strlen(character->fish_audio_voice)
                : 0,
        });

    const mano_script_voice_rule_flags_t flags = {
        (line->voice != NULL && line->voice[0] != '\0') || line->voice_ready,
        speakable,
    };

    return mano_script_voice_line_generatable(
        flags, line->text, line->text != NULL ? strlen(line->text) : 0);
}

static char *mano_script_voice_copy_text(const char *text) {
    if (text == NULL || text[0] == '\0') {
        return NULL;
    }

    const size_t size = strlen(text);
    char *copy = malloc(size + 1U);

    if (copy != NULL) {
        memcpy(copy, text, size + 1U);
    }

    return copy;
}

mano_status_t
mano_script_voice_plan_speech(const mano_character_t *speaker, const char *text,
                              size_t text_size,
                              mano_script_voice_speech_plan_t *out) {
    if (speaker == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    memset(out, 0, sizeof(*out));
    const char *sniffed = mano_text_guess_language(text, text_size);
    const char *code = mano_tts_code(speaker->speech_language);

    if (speaker->speech_language > MANO_TTS_LANGUAGE_ORIGINAL &&
        speaker->speech_language < MANO_TTS_LANGUAGE_COUNT && code != NULL &&
        code[0] != '\0' && (sniffed == NULL || strcmp(sniffed, code) != 0)) {
        const char *name = mano_tts_name(speaker->speech_language);
        out->language = mano_script_voice_copy_text(code);

        out->target_language =
            mano_script_voice_copy_text(name != NULL ? name : code);

        if (out->language == NULL || out->target_language == NULL) {
            mano_script_voice_speech_plan_destroy(out);
            return MANO_ERR_ALLOC;
        }

        for (size_t i = 0; i < speaker->terms.count; ++i) {
            const mano_story_term_t *entry = speaker->terms.items + i;

            if (entry->source == NULL || text == NULL || text_size == 0 ||
                entry->source[0] == '\0') {
                continue;
            }

            const size_t source_size = strlen(entry->source);
            bool found = false;

            for (size_t at = 0; at + source_size <= text_size; ++at) {
                if (memcmp(text + at, entry->source, source_size) == 0) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                continue;
            }

            if (out->term_count == out->term_capacity) {
                const size_t capacity =
                    out->term_capacity == 0U ? 4U : out->term_capacity * 2U;

                mano_glossary_term_t *terms =
                    realloc(out->terms, capacity * sizeof(*terms));

                if (terms == NULL) {
                    mano_script_voice_speech_plan_destroy(out);
                    return MANO_ERR_ALLOC;
                }

                out->terms = terms;
                out->term_capacity = capacity;
            }

            char *source = mano_script_voice_copy_text(entry->source);
            char *target = mano_script_voice_copy_text(entry->target);

            if (source == NULL || target == NULL) {
                free(source);
                free(target);
                mano_script_voice_speech_plan_destroy(out);
                return MANO_ERR_ALLOC;
            }

            out->terms[out->term_count].source = source;
            out->terms[out->term_count].source_size = source_size;
            out->terms[out->term_count].target = target;
            out->terms[out->term_count].target_size = strlen(target);
            ++out->term_count;
        }

        return MANO_OK;
    }

    out->language = mano_script_voice_copy_text(sniffed);

    if (sniffed != NULL && sniffed[0] != '\0' && out->language == NULL) {
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}
