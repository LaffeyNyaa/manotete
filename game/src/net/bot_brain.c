#include "manotete/game/net/bot_brain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/bot_brain_tone.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/text/utf8.h"

const char *mano_bot_gender_word(mano_gender_kind_t gender) {
    switch (gender) {
    case MANO_GENDER_MALE:
        return "he/him";
    case MANO_GENDER_FEMALE:
        return "she/her";
    default:
        return "they/them";
    }
}

char *mano_bot_present_label(const char *name, size_t name_size,
                             mano_gender_kind_t gender) {
    const char *word = mano_bot_gender_word(gender);
    const size_t word_size = strlen(word);
    char *out = malloc(name_size + word_size + 4U);

    if (out == NULL) {
        return NULL;
    }

    size_t used = 0U;

    if (name_size != 0U && name != NULL) {
        memcpy(out, name, name_size);
        used = name_size;
    }

    out[used++] = ' ';
    out[used++] = '(';
    memcpy(out + used, word, word_size);
    used += word_size;
    out[used++] = ')';
    out[used] = '\0';
    return out;
}

char *mano_bot_item_label(const mano_item_definition_t *entry) {
    if (entry == NULL) {
        return mano_net_str_dup("", 0U);
    }

    char id[32];
    const int id_len = snprintf(id, sizeof(id), "#%u", entry->id);
    const char *name = entry->name != NULL ? entry->name : "";
    const char *desc = entry->description != NULL ? entry->description : "";

    // Fold description line breaks and tabs to single spaces so the label stays
    // on one prompt line.
    char *flat = malloc(strlen(desc) + 1U);

    if (flat == NULL) {
        return NULL;
    }

    size_t used = 0U;

    for (size_t index = 0U; desc[index] != '\0'; ++index) {
        const char ch = desc[index];

        if (ch == '\n' || ch == '\r' || ch == '\t') {
            if (used != 0U && flat[used - 1U] != ' ') {
                flat[used++] = ' ';
            }
        } else {
            flat[used++] = ch;
        }
    }

    flat[used] = '\0';

    const size_t total =
        (size_t)id_len + 1U + strlen(name) + (used != 0U ? 3U + used : 0U) + 1U;

    char *out = malloc(total);

    if (out != NULL) {
        char *p = out;
        memcpy(p, id, (size_t)id_len);
        p += id_len;
        *p++ = ' ';
        const size_t name_size = strlen(name);
        memcpy(p, name, name_size);
        p += name_size;

        if (used != 0U) {
            memcpy(p, " - ", 3U);
            p += 3U;
            memcpy(p, flat, used);
            p += used;
        }

        *p = '\0';
    }

    free(flat);
    return out;
}

char *mano_bot_system_prompt(const char *character_name,
                             size_t character_name_size, const char *persona,
                             size_t persona_size, mano_gender_kind_t gender,
                             const char *background, size_t background_size) {
    const char *word = mano_bot_gender_word(gender);
    const char *prefix = "You are ";
    const char *mid = " (";

    const char *suffix = "). Speak in character, stay in the scene, and use "
                         "the available tools to act.\n";

    size_t total = strlen(prefix) + character_name_size + strlen(mid) +
                   strlen(word) + strlen(suffix) + persona_size +
                   background_size + 32U;

    char *out = malloc(total + 1U);

    if (out == NULL) {
        return NULL;
    }

    size_t used = 0U;
#define APPEND_LIT(L)                                                          \
    do {                                                                       \
        memcpy(out + used, (L), strlen(L));                                    \
        used += strlen(L);                                                     \
    } while (0)

    APPEND_LIT(prefix);

    if (character_name != NULL && character_name_size != 0U) {
        memcpy(out + used, character_name, character_name_size);
        used += character_name_size;
    }

    APPEND_LIT(mid);
    APPEND_LIT(word);
    APPEND_LIT(suffix);

    if (persona != NULL && persona_size != 0U) {
        APPEND_LIT("Persona: ");
        memcpy(out + used, persona, persona_size);
        used += persona_size;
        APPEND_LIT("\n");
    }

    if (background != NULL && background_size != 0U) {
        APPEND_LIT("Background: ");
        memcpy(out + used, background, background_size);
        used += background_size;
        APPEND_LIT("\n");
    }

#undef APPEND_LIT
    out[used] = '\0';
    return out;
}

char *mano_bot_situational_prompt(const mano_bot_situation_t *situation) {
    if (situation == NULL) {
        return mano_net_str_dup("", 0U);
    }

    char *out = mano_net_str_dup("", 0U);

    if (out == NULL) {
        return NULL;
    }

    size_t used = strlen(out);
    char *section = NULL;

#define ADD_SECTION(TITLE, VALUE)                                              \
    do {                                                                       \
        section =                                                              \
            mano_net_str_dup((VALUE), (VALUE) != NULL ? strlen(VALUE) : 0U);   \
        if (section != NULL) {                                                 \
            const size_t a = strlen(TITLE);                                    \
            const size_t b = strlen(section);                                  \
            char *grown = realloc(out, used + a + b + 3U);                     \
            if (grown != NULL) {                                               \
                out = grown;                                                   \
                memcpy(out + used, (TITLE), a);                                \
                used += a;                                                     \
                memcpy(out + used, section, b);                                \
                used += b;                                                     \
                out[used++] = '\n';                                            \
                out[used] = '\0';                                              \
            }                                                                  \
            free(section);                                                     \
            section = NULL;                                                    \
        }                                                                      \
    } while (0)

    ADD_SECTION("Scene: ", situation->scene_name);

    for (size_t index = 0U; index < situation->present_names.count; ++index) {
        ADD_SECTION("Present: ", situation->present_names.items[index]);
    }

    for (size_t index = 0U; index < situation->adjacent_names.count; ++index) {
        ADD_SECTION("Adjacent: ", situation->adjacent_names.items[index]);
    }

    if (situation->nearby_listeners) {
        ADD_SECTION("", "Listeners nearby in earshot.");
    }

    ADD_SECTION("Expression: ", situation->expression);
    ADD_SECTION("Tone: ", situation->tone);

    for (size_t index = 0U; index < situation->held_items.count; ++index) {
        ADD_SECTION("Holding: ", situation->held_items.items[index]);
    }

    for (size_t index = 0U; index < situation->floor_items.count; ++index) {
        ADD_SECTION("On floor: ", situation->floor_items.items[index]);
    }

    ADD_SECTION("Memo: ", situation->memo);
#undef ADD_SECTION
    return out;
}

char *mano_bot_heard_text(const char *speaker, size_t speaker_size,
                          const char *text, size_t text_size) {
    if (text == NULL) {
        text_size = 0U;
    }

    if (speaker == NULL || speaker_size == 0U) {
        return mano_net_str_dup(text, text_size);
    }

    char *out = malloc(speaker_size + 2U + text_size + 1U);

    if (out == NULL) {
        return NULL;
    }

    memcpy(out, speaker, speaker_size);
    out[speaker_size] = ':';
    out[speaker_size + 1U] = ' ';

    if (text_size != 0U) {
        memcpy(out + speaker_size + 2U, text, text_size);
    }

    out[speaker_size + 2U + text_size] = '\0';
    return out;
}

mano_chat_tool_t *mano_bot_tools(bool can_move, const char *const *expressions,
                                 size_t expression_count, bool tone_available,
                                 const char *const *presets,
                                 size_t preset_count, size_t *out_count) {
    (void)expressions;
    (void)presets;
    size_t capacity = 8U + expression_count + preset_count;
    mano_chat_tool_t *tools = calloc(capacity, sizeof(*tools));

    if (tools == NULL) {
        if (out_count != NULL) {
            *out_count = 0U;
        }

        return NULL;
    }

    size_t count = 0U;
    const char *token_list = mano_tone_token_list();

    if (can_move) {
        tools[count++] = (mano_chat_tool_t){
            "move_scene",
            10U,
            "Move to an adjacent scene named in the situational prompt.",
            61U,
            "{\"type\":\"object\",\"properties\":{\"scene\":{\"type\":"
            "\"string\"}},\"required\":[\"scene\"]}",
            95U};
    }

    if (expression_count != 0U) {
        tools[count++] = (mano_chat_tool_t){
            "set_expression",
            14U,
            "Switch to one of this character's expressions.",
            48U,
            "{\"type\":\"object\",\"properties\":{\"expression\":{\"type\":"
            "\"string\"}},\"required\":[\"expression\"]}",
            109U};
    }

    if (tone_available && token_list != NULL) {
        tools[count++] =

            (mano_chat_tool_t){"set_delivery_tone",
                               17U,
                               "Set the delivery tone of later lines.",
                               37U,
                               token_list,
                               strlen(token_list)};
    }

    if (preset_count != 0U) {
        tools[count++] =

            (mano_chat_tool_t){"speak_preset",
                               12U,
                               "Speak one of this character's presets.",
                               38U,
                               "{\"type\":\"object\",\"properties\":{\"name\":{"
                               "\"type\":\"string\"}},\"required\":[\"name\"]}",
                               92U};
    }

    tools[count++] = (mano_chat_tool_t){
        "set_memo",
        8U,
        "Keep a short note for later rounds.",
        35U,
        "{\"type\":\"object\",\"properties\":{\"memo\":{\"type\":\"string\"}}}",
        62U};

    tools[count++] =

        (mano_chat_tool_t){"do_nothing",
                           10U,
                           "End this round without speaking.",
                           32U,
                           "{\"type\":\"object\",\"properties\":{}}",
                           36U};

    tools[count++] =

        (mano_chat_tool_t){"item_search",
                           11U,
                           "Search the current scene floor for an item.",
                           43U,
                           "{\"type\":\"object\",\"properties\":{}}",
                           36U};

    tools[count++] = (mano_chat_tool_t){
        "item_action",
        11U,
        "Show, give or drop an item by its numeric id.",
        46U,
        "{\"type\":\"object\",\"properties\":{\"action\":{\"type\":\"string\"},"
        "\"id\":{\"type\":\"integer\"}},\"required\":[\"action\",\"id\"]}",
        138U};

    if (out_count != NULL) {
        *out_count = count;
    }

    // Descriptor texts are literals owned by this translation unit; caller
    // frees only the returned array.
    return tools;
}

mano_tts_tone_t mano_bot_tone_from_token(const char *token, size_t token_size) {
    const mano_tone_token_entry_t *entry =
        mano_tone_token_find(token, token_size);

    return entry != NULL ? entry->tone : MANO_TTS_TONE_DEFAULT;
}

const char *mano_bot_tone_token(mano_tts_tone_t tone) {
    for (size_t index = 0U; index < MANO_TTS_TONE_COUNT; ++index) {
        if ((mano_tts_tone_t)index == tone) {
            return mano_tone_token_list();
        }
    }

    return "";
}

mano_bot_content_cleaning_t mano_bot_sanitize_content(const char *content,
                                                      size_t content_size) {
    mano_bot_content_cleaning_t result = {NULL, false};
    char *copy = mano_net_str_dup(content, content_size);

    if (copy == NULL) {
        return result;
    }

    // Strip paired <think>...</think> blocks case-insensitively; an unclosed
    // opener swallows the rest and a body with no opener ends at its last
    // closer.
    size_t used = 0U;
    const char *cursor = copy;

    while (*cursor != '\0') {
        const char *open = NULL;

        for (const char *p = cursor; *p != '\0'; ++p) {
            if (mano_net_text_fold_equal(p, 7U, "<think>", 7U)) {
                open = p;
                break;
            }
        }

        if (open == NULL) {
            const size_t tail = strlen(cursor);
            memmove(copy + used, cursor, tail + 1U);
            used += tail;
            break;
        }

        const size_t lead = (size_t)(open - cursor);
        memmove(copy + used, cursor, lead);
        used += lead;
        result.stripped = true;

        const char *close = open + 7U;

        while (*close != '\0' &&
               !mano_net_text_fold_equal(close, 8U, "</think>", 8U)) {
            ++close;
        }

        cursor = *close != '\0' ? close + 8U : close;
    }

    copy[used] = '\0';
    size_t start = 0U;
    size_t end = used;
    mano_utf8_trim_ascii(copy, used, &start, &end);
    memmove(copy, copy + start, end);
    copy[end] = '\0';
    result.text = copy;
    return result;
}

bool mano_bot_text_valid_utf8(const char *text, size_t size) {
    if (text == NULL) {
        return size == 0U;
    }

    for (size_t offset = 0U; offset < size;) {
        const mano_utf8_codepoint_t unit = mano_utf8_decode(text, size, offset);

        if (unit.code == 0xFFFDU || unit.length == 1U) {
            if ((unsigned char)text[offset] >= 0x80U) {
                return false;
            }
        }

        offset += unit.length;
    }

    return true;
}

size_t mano_bot_utf8_prefix(const char *text, size_t size, size_t limit) {
    if (text == NULL) {
        return 0U;
    }

    return mano_text_utf8_prefix_length(text, size, limit);
}

size_t mano_bot_spoken_text(const char *text, size_t size) {
    if (text == NULL) {
        return 0U;
    }

    return mano_text_utf8_prefix_length(text, size,
                                        MANO_NET_CHAT_CAPACITY - 1U);
}

uint32_t mano_bot_thinking_budget(const char *model, size_t model_size) {
    if (model != NULL &&
        mano_net_text_fold_equal(model, model_size, "qwen4-max", 9U)) {
        return 0U;
    }

    return 1024U;
}

bool mano_bot_media_needs_resolve(const char *path, size_t path_size,
                                  const char *rel, size_t rel_size) {
    return (path == NULL || path_size == 0U) && rel != NULL && rel_size != 0U;
}

bool mano_bot_context_needs_compression(uint32_t prompt_tokens) {
    return prompt_tokens >= 12000U;
}

char *mano_bot_transcript_text(const mano_chat_message_t *messages,
                               size_t count) {
    char *out = mano_net_str_dup("", 0U);

    if (out == NULL) {
        return NULL;
    }

    size_t used = 0U;

    for (size_t index = 0U; index < count; ++index) {
        const mano_chat_message_t *msg = &messages[index];
        const char *role = msg->role != NULL ? msg->role : "";
        const char *content = msg->content != NULL ? msg->content : "";
        const size_t role_size = strlen(role);
        const size_t content_size = strlen(content);
        const size_t parts = role_size + 2U + content_size + 2U;
        char *grown = realloc(out, used + parts);

        if (grown == NULL) {
            break;
        }

        out = grown;
        memcpy(out + used, role, role_size);
        used += role_size;
        memcpy(out + used, ": ", 2U);
        used += 2U;
        memcpy(out + used, content, content_size);
        used += content_size;
        out[used++] = '\n';
        out[used] = '\0';
    }

    return out;
}

size_t mano_bot_compression_messages(const mano_chat_message_t *transcript,
                                     size_t count, mano_chat_message_t *out) {
    if (out == NULL || count == 0U) {
        return 0U;
    }

    out[0] = (mano_chat_message_t){
        "system",
        6U,
        "Summarize this conversation faithfully in a few lines.",
        54U,
        NULL,
        0U,
        NULL,
        0U};

    out[1] = (mano_chat_message_t){
        "user",
        4U,
        transcript != NULL ? transcript[0].content : "",
        transcript != NULL && transcript[0].content != NULL
            ? transcript[0].content_size
            : 0U,
        NULL,
        0U,
        NULL,
        0U};

    return 2U;
}
