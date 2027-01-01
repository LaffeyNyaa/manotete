#include "manotete/game/net/character_json.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/text.h"
#include "manotete/game/net/net_collections.h"

#define FIELD(name) (name), sizeof(name) - 1U

static void parse_expressions(const mano_json_t *root,
                              mano_character_expression_json_list_t *out) {
    const mano_json_t *array = mano_json_get(root, FIELD("expressions"));

    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *item = array->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT ||
            !mano_json_fields_has_string(item, FIELD("name")) ||
            !mano_json_fields_has_string(item, FIELD("sprite"))) {
            continue;
        }

        mano_character_expression_json_t entry = {0};
        (void)mano_json_fields_text_or(item, FIELD("name"), &entry.name);
        (void)mano_json_fields_text_or(item, FIELD("sprite"), &entry.sprite);

        bool non_humanoid = false;

        if (mano_json_fields_has_boolean(item, FIELD("non_humanoid")) &&
            mano_json_fields_read_boolean(item, FIELD("non_humanoid"),
                                          &non_humanoid) == MANO_OK) {
            entry.has_non_humanoid = true;
            entry.non_humanoid = non_humanoid;
        }

        MANO_NET_LIST_PUSH(out, entry);
    }
}

static void parse_presets(const mano_json_t *root,
                          mano_character_preset_json_list_t *out) {
    const mano_json_t *array = mano_json_get(root, FIELD("presets"));

    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *item = array->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT ||
            !mano_json_fields_has_string(item, FIELD("text"))) {
            continue;
        }

        mano_character_preset_json_t entry = {0};
        (void)mano_json_fields_text_or(item, FIELD("text"), &entry.text);

        if (mano_json_fields_has_string(item, FIELD("name"))) {
            (void)mano_json_fields_text_or(item, FIELD("name"), &entry.name);
        }

        char *voice = NULL;
        (void)mano_json_fields_text_or(item, FIELD("voice"), &voice);

        if (voice != NULL && voice[0] != '\0') {
            entry.voice = voice;
        } else {
            free(voice);
        }

        MANO_NET_LIST_PUSH(out, entry);
    }
}

static void parse_terms(const mano_json_t *root, mano_story_term_list_t *out) {
    const mano_json_t *array = mano_json_get(root, FIELD("terms"));

    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *item = array->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT ||
            !mano_json_fields_has_string(item, FIELD("source")) ||
            !mano_json_fields_has_string(item, FIELD("target"))) {
            continue;
        }

        mano_story_term_t entry = {0};
        (void)mano_json_fields_text_or(item, FIELD("source"), &entry.source);
        (void)mano_json_fields_text_or(item, FIELD("target"), &entry.target);
        MANO_NET_LIST_PUSH(out, entry);
    }
}

static void parse_color(const mano_json_t *color,
                        mano_character_color_json_t *out) {
    if (color == NULL || color->kind != MANO_JSON_ARRAY ||
        color->child == NULL || color->child->next == NULL ||
        color->child->next->next == NULL) {
        return;
    }

    size_t channel = 0U;

    for (const mano_json_t *item = color->child; item != NULL && channel < 3U;
         item = item->next, ++channel) {
        if (item->kind != MANO_JSON_NUMBER) {
            continue;
        }

        const int value = mano_json_fields_clamped_int(item);

        out->value[channel] =
            value < 0 ? 0U : (value > 255 ? 255U : (uint8_t)value);

        out->present[channel] = true;
    }
}

void mano_character_json_destroy(mano_character_json_t *parsed) {
    if (parsed == NULL) {
        return;
    }

    mano_text_release(&parsed->name);
    mano_text_release(&parsed->fish_audio_voice);
    mano_text_release(&parsed->voice);
    mano_text_release(&parsed->persona);

    for (size_t index = 0U; index < parsed->expressions.count; ++index) {
        mano_text_release(&parsed->expressions.items[index].name);
        mano_text_release(&parsed->expressions.items[index].sprite);
    }

    MANO_NET_LIST_DESTROY(&parsed->expressions);

    for (size_t index = 0U; index < parsed->presets.count; ++index) {
        mano_text_release(&parsed->presets.items[index].text);
        mano_text_release(&parsed->presets.items[index].name);
        mano_text_release(&parsed->presets.items[index].voice);
    }

    MANO_NET_LIST_DESTROY(&parsed->presets);

    for (size_t index = 0U; index < parsed->terms.count; ++index) {
        mano_text_release(&parsed->terms.items[index].source);
        mano_text_release(&parsed->terms.items[index].target);
    }

    MANO_NET_LIST_DESTROY(&parsed->terms);
}

mano_status_t mano_parse_character_json(const char *text, size_t size,
                                        mano_character_json_t *out) {
    if (out == NULL) {
        return MANO_ERR_PARSE;
    }

    memset(out, 0, sizeof(*out));

    mano_json_t *root = NULL;

    if (mano_json_parse(text, size, &root) != MANO_OK || root == NULL ||
        root->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(root);
        return MANO_ERR_PARSE;
    }

    if (mano_json_fields_has_string(root, FIELD("name"))) {
        (void)mano_json_fields_text_or(root, FIELD("name"), &out->name);
    }

    const mano_json_t *color = mano_json_get(root, FIELD("color"));

    if (color != NULL && color->kind == MANO_JSON_ARRAY) {
        parse_color(color, &out->color);

        out->has_color = out->color.present[0] && out->color.present[1] &&
                         out->color.present[2];
    }

    int gender = 0;

    if (mano_json_fields_read_numeric_int(root, FIELD("gender"), &gender) ==
        MANO_OK) {
        if (gender < 0) {
            gender = 0;
        } else if (gender > MANO_GENDER_OTHER) {
            gender = MANO_GENDER_OTHER;
        }

        out->has_gender = true;
        out->gender = (mano_gender_kind_t)gender;
    }

    bool humanoid = false;

    if (mano_json_fields_has_boolean(root, FIELD("humanoid")) &&
        mano_json_fields_read_boolean(root, FIELD("humanoid"), &humanoid) ==
            MANO_OK) {
        out->has_humanoid = true;
        out->humanoid = humanoid;
    }

    int language = 0;

    if (mano_json_fields_read_numeric_int(root, FIELD("tts_language"),
                                          &language) == MANO_OK) {
        if (language < 0) {
            language = 0;
        } else if (language >= MANO_TTS_LANGUAGE_COUNT) {
            language = MANO_TTS_LANGUAGE_COUNT - 1;
        }

        out->has_speech_language = true;
        out->speech_language = (mano_tts_language_t)language;
    }

    if (mano_json_fields_has_string(root, FIELD("fish_audio_voice"))) {
        (void)mano_json_fields_text_or(root, FIELD("fish_audio_voice"),
                                       &out->fish_audio_voice);
    }

    if (mano_json_fields_has_string(root, FIELD("voice"))) {
        (void)mano_json_fields_text_or(root, FIELD("voice"), &out->voice);
    }

    if (mano_json_fields_has_string(root, FIELD("persona"))) {
        (void)mano_json_fields_text_or(root, FIELD("persona"), &out->persona);
    }

    parse_expressions(root, &out->expressions);
    parse_presets(root, &out->presets);
    parse_terms(root, &out->terms);

    mano_json_destroy(root);
    return MANO_OK;
}
