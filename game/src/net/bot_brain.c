#include "manotete/game/net/bot_brain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/online/chat.h"
#include "manotete/game/net/bot_brain_tone.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/text/utf8.h"

#define MANO_BOT_CONTEXT_TOKEN_LIMIT 100000U

typedef struct bot_text {
    char *data;
    size_t size;
    size_t capacity;
} bot_text_t;

static bool bot_text_append(bot_text_t *text, const char *part, size_t size) {
    if (size == 0U) {
        return true;
    }

    if (text->size + size + 1U > text->capacity) {
        size_t next = text->capacity == 0U ? 64U : text->capacity;

        while (next < text->size + size + 1U) {
            next *= 2U;
        }

        char *grown = realloc(text->data, next);

        if (grown == NULL) {
            return false;
        }

        text->data = grown;
        text->capacity = next;
    }

    memcpy(text->data + text->size, part, size);
    text->size += size;
    text->data[text->size] = '\0';
    return true;
}

static bool bot_text_lit(bot_text_t *text, const char *literal) {
    return bot_text_append(text, literal, strlen(literal));
}

static bool bot_text_cstr(bot_text_t *text, const char *value) {
    return bot_text_append(text, value != NULL ? value : "",
                           value != NULL ? strlen(value) : 0U);
}

static char *bot_text_take(bot_text_t *text) {
    if (text->data == NULL) {
        return mano_net_str_dup("", 0U);
    }

    return text->data;
}

static char *fold_single_line(const char *value) {
    const size_t size = value != NULL ? strlen(value) : 0U;
    char *folded = malloc(size + 1U);

    if (folded == NULL) {
        return NULL;
    }

    size_t used = 0U;
    bool pending_space = false;

    for (size_t index = 0U; index < size; ++index) {
        const char ch = value[index];

        if (ch == '\n' || ch == '\r' || ch == '\t') {
            pending_space = true;
            continue;
        }

        if (pending_space && used != 0U) {
            folded[used++] = ' ';
        }

        pending_space = false;
        folded[used++] = ch;
    }

    folded[used] = '\0';
    size_t start = 0U;
    size_t length = 0U;
    mano_utf8_trim_ascii(folded, used, &start, &length);

    if (start != 0U) {
        memmove(folded, folded + start, length);
    }

    folded[length] = '\0';
    return folded;
}

static bool join_names(bot_text_t *text, char *const *names, size_t count) {
    for (size_t index = 0U; index < count; ++index) {
        if (index != 0U) {
            bot_text_lit(text, ", ");
        }

        bot_text_cstr(text, names[index]);
    }

    return true;
}

static char *join_name_array(char *const *names, size_t count) {
    bot_text_t text = {0};

    for (size_t index = 0U; index < count; ++index) {
        if (index != 0U) {
            bot_text_lit(&text, ", ");
        }

        bot_text_cstr(&text, names[index]);
    }

    return bot_text_take(&text);
}

const char *mano_bot_gender_word(mano_gender_kind_t gender) {
    switch (gender) {
    case MANO_GENDER_MALE:
        return "male";
    case MANO_GENDER_FEMALE:
        return "female";
    default:
        return "other";
    }
}

char *mano_bot_present_label(const char *name, size_t name_size,
                             mano_gender_kind_t gender) {
    const char *word = mano_bot_gender_word(gender);
    const size_t word_size = strlen(word);
    bot_text_t text = {0};

    bot_text_append(&text, name != NULL ? name : "", name_size);
    bot_text_lit(&text, " (");
    bot_text_append(&text, word, word_size);
    bot_text_lit(&text, ")");
    return bot_text_take(&text);
}

char *mano_bot_item_label(const mano_item_definition_t *entry) {
    if (entry == NULL) {
        return mano_net_str_dup("", 0U);
    }

    char id[32];
    const int id_len = snprintf(id, sizeof(id), "#%u", entry->id);
    const char *name = entry->name != NULL ? entry->name : "";

    const char *description =
        entry->description != NULL ? entry->description : "";

    char *folded = fold_single_line(description);
    bot_text_t text = {0};

    bot_text_append(&text, id, (size_t)id_len);
    bot_text_lit(&text, " ");
    bot_text_cstr(&text, name);

    if (folded != NULL && folded[0] != '\0') {
        bot_text_lit(&text, " - ");
        bot_text_cstr(&text, folded);
    }

    free(folded);
    return bot_text_take(&text);
}

char *mano_bot_system_prompt(const char *character_name,
                             size_t character_name_size, const char *persona,
                             size_t persona_size, mano_gender_kind_t gender,
                             const char *background, size_t background_size) {
    bot_text_t text = {0};

    bot_text_lit(&text, "You are a character in the game world, and you play ");

    bot_text_append(&text, character_name != NULL ? character_name : "",
                    character_name_size);

    bot_text_lit(&text, ". You are ");
    bot_text_lit(&text, mano_bot_gender_word(gender));

    bot_text_lit(
        &text,
        ". Your replies are treated directly as your speech; you cannot speak "
        "while the speech cooldown is active. Your speech is perceived by "
        "everyone in the current scene as text. When the room synthesizes "
        "voices, everyone in the current scene hears it too, and the sound "
        "carries to everyone within earshot in nearby scenes. You can call "
        "tools regardless of the speech cooldown. Your speech is spoken "
        "dialogue only: never narrate facial expressions, gestures, actions or "
        "inner thoughts, and never put anything in parentheses or brackets; "
        "say everything out loud as plain spoken sentences. Say exactly one "
        "sentence per reply; you will be prompted again after each delivered "
        "utterance, so continue longer thoughts over your following replies. "
        "Never speak to yourself: you never answer or continue your own "
        "utterances, and you only speak when somebody else can perceive you."
        "\n\nYour persona is as follows:\n\n---\n");

    bot_text_append(&text, persona != NULL ? persona : "", persona_size);
    bot_text_lit(&text, "\n---");

    if (background != NULL && background_size != 0U) {
        bot_text_lit(&text, "\n\nThe world background is as follows:\n\n---\n");
        bot_text_append(&text, background, background_size);
        bot_text_lit(&text, "\n---");
    }

    return bot_text_take(&text);
}

char *mano_bot_situational_prompt(const mano_bot_situation_t *situation) {
    if (situation == NULL) {
        return mano_net_str_dup("", 0U);
    }

    bot_text_t text = {0};
    bot_text_lit(&text, "Current scene: ");
    bot_text_cstr(&text, situation->scene_name);
    bot_text_lit(&text, ". ");

    if (situation->present_names.count != 0U) {
        bot_text_lit(&text, "Present here: ");

        join_names(&text, situation->present_names.items,
                   situation->present_names.count);

        bot_text_lit(&text, ".");
    } else if (situation->nearby_listeners) {
        bot_text_lit(
            &text, "Nobody is in this scene, but people nearby can hear you.");
    } else {
        bot_text_lit(&text, "You are alone.");
    }

    if (situation->adjacent_names.count != 0U) {
        bot_text_lit(&text, "\nAdjacent scenes: ");

        join_names(&text, situation->adjacent_names.items,
                   situation->adjacent_names.count);

        bot_text_lit(&text, ".");
    }

    if (situation->expression != NULL && situation->expression[0] != '\0') {
        bot_text_lit(&text, "\nYour current expression: ");
        bot_text_cstr(&text, situation->expression);
        bot_text_lit(&text, ".");
    }

    if (situation->tone != NULL && situation->tone[0] != '\0') {
        bot_text_lit(&text, "\nYour current delivery tone: ");
        bot_text_cstr(&text, situation->tone);
        bot_text_lit(&text, ".");
    }

    if (situation->held_items.count != 0U) {
        bot_text_lit(&text, "\nItems you hold: ");

        join_names(&text, situation->held_items.items,
                   situation->held_items.count);

        bot_text_lit(&text, ".");
    }

    if (situation->floor_items.count != 0U) {
        bot_text_lit(&text, "\nItems on the floor here: ");

        join_names(&text, situation->floor_items.items,
                   situation->floor_items.count);

        bot_text_lit(&text, ".");
    }

    if (situation->memo != NULL && situation->memo[0] != '\0') {
        bot_text_lit(&text, "\nYour memo: ");
        bot_text_cstr(&text, situation->memo);

        bot_text_lit(&text,
                     ". This note is yours alone: nobody else can see it, and "
                     "it stays until you change it.");
    }

    return bot_text_take(&text);
}

char *mano_bot_heard_text(const char *speaker, size_t speaker_size,
                          const char *text, size_t text_size) {
    if (speaker == NULL || speaker_size == 0U) {
        return mano_net_str_dup(text != NULL ? text : "", text_size);
    }

    bot_text_t out = {0};
    bot_text_append(&out, speaker, speaker_size);
    bot_text_lit(&out, ": ");
    bot_text_append(&out, text != NULL ? text : "", text_size);
    return bot_text_take(&out);
}

static mano_status_t push_tool(mano_chat_tool_t *tools, size_t *count,
                               const char *name, const char *description,
                               const char *parameters_json) {
    const size_t name_size = strlen(name);
    const size_t description_size = strlen(description);
    const size_t parameters_size = strlen(parameters_json);
    char *name_copy = mano_net_str_dup(name, name_size);
    char *description_copy = mano_net_str_dup(description, description_size);
    char *parameters_copy = mano_net_str_dup(parameters_json, parameters_size);

    if (name_copy == NULL || description_copy == NULL ||
        parameters_copy == NULL) {
        free(name_copy);
        free(description_copy);
        free(parameters_copy);
        return MANO_ERR_ALLOC;
    }

    tools[*count] =

        (mano_chat_tool_t){name_copy,        name_size,       description_copy,
                           description_size, parameters_copy, parameters_size};

    ++(*count);
    return MANO_OK;
}

void mano_bot_tools_destroy(mano_chat_tool_t *tools, size_t count) {
    if (tools == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        free((char *)tools[index].name);
        free((char *)tools[index].description);
        free((char *)tools[index].parameters_json);
    }

    free(tools);
}

mano_chat_tool_t *mano_bot_tools(bool can_move, const char *const *expressions,
                                 size_t expression_count, bool tone_available,
                                 const char *const *presets,
                                 size_t preset_count, size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    mano_chat_tool_t *tools = calloc(11U, sizeof(*tools));

    if (tools == NULL) {
        return NULL;
    }

    size_t count = 0U;

    if (can_move &&
        push_tool(
            tools, &count, "move_to_adjacent_scene",
            "Walk from the scene you are in to a scene adjacent to it. The "
            "adjacent scenes are listed in your current situation.",
            "{\"type\":\"object\",\"properties\":{\"scene\":{\"type\":"
            "\"string\",\"description\":\"The name of the adjacent scene to "
            "walk to\"}},\"required\":[\"scene\"]}") != MANO_OK) {
        goto fail;
    }

    if (push_tool(tools, &count, "query_path_to_scene",
                  "List the scenes to walk through, in order, to reach any "
                  "scene of the map.",
                  "{\"type\":\"object\",\"properties\":{\"scene\":{\"type\":"
                  "\"string\",\"description\":\"The name of the scene to "
                  "find a path to\"}},\"required\":[\"scene\"]}") != MANO_OK) {
        goto fail;
    }

    if (expression_count != 0U) {
        char *joined =
            join_name_array((char *const *)expressions, expression_count);

        bot_text_t description = {0};

        bot_text_lit(&description,
                     "Change the expression your character currently shows."
                     "\n\nAvailable expressions: ");

        bot_text_cstr(&description, joined);
        free(joined);

        const mano_status_t ok = push_tool(
            tools, &count, "switch_expression", description.data,
            "{\"type\":\"object\",\"properties\":{\"expression\":{\"type\":"
            "\"string\",\"description\":\"The name of the expression to "
            "show\"}},\"required\":[\"expression\"]}");

        free(description.data);

        if (ok != MANO_OK) {
            goto fail;
        }
    }

    if (preset_count != 0U) {
        char *joined = join_name_array((char *const *)presets, preset_count);
        bot_text_t description = {0};

        bot_text_lit(
            &description,
            "Speak one of your character's own preset lines instead of writing "
            "your own. Calling this delivers that preset's text as your "
            "utterance, with the preset's recorded voice when it has one, and "
            "whatever else you wrote in the same reply goes unspoken.\n\n"
            "Available presets: ");

        bot_text_cstr(&description, joined);
        free(joined);

        const mano_status_t ok = push_tool(
            tools, &count, "speak_preset", description.data,
            "{\"type\":\"object\",\"properties\":{\"preset\":{\"type\":"
            "\"string\",\"description\":\"The name of the preset line to "
            "speak\"}},\"required\":[\"preset\"]}");

        free(description.data);

        if (ok != MANO_OK) {
            goto fail;
        }
    }

    if (tone_available) {
        char *tokens = mano_tone_token_list();
        bot_text_t description = {0};

        bot_text_lit(
            &description,
            "Set how all your later replies are delivered; the tone lasts "
            "until you change it again. Omit the tone to clear it.\n\n"
            "Available tones: ");

        bot_text_cstr(&description, tokens);
        free(tokens);

        const mano_status_t ok = push_tool(
            tools, &count, "set_delivery_tone", description.data,
            "{\"type\":\"object\",\"properties\":{\"tone\":{\"type\":"
            "\"string\",\"enum\":[\"happy\",\"sad\",\"angry\",\"gentle\","
            "\"excited\",\"fearful\"],\"description\":\"The delivery tone for "
            "all your later replies; omit it to clear the tone\"}}}");

        free(description.data);

        if (ok != MANO_OK) {
            goto fail;
        }
    }

    if (push_tool(
            tools, &count, "set_memo",
            "Keep one note to yourself that every later round reads back, even "
            "after your conversation was summarized away; nobody but you ever "
            "sees it. Write down what must not be forgotten: facts you "
            "learned, agreements you made, what you are investigating and how "
            "far you got. The note is a single block of text that replaces the "
            "previous one, so rewrite the whole note you want kept, and keep "
            "it short. Omit the text to clear the note.",
            "{\"type\":\"object\",\"properties\":{\"memo\":{\"type\":"
            "\"string\",\"description\":\"The whole note to keep from now on; "
            "empty or omitted clears it\"}}}") != MANO_OK ||
        push_tool(tools, &count, "search_item",
                  "Search the scene you are in for an item lying on its floor "
                  "and pick one up if you find it. The items on the floor "
                  "here are listed in your current situation.",
                  "{\"type\":\"object\",\"properties\":{}}") != MANO_OK ||
        push_tool(tools, &count, "show_item",
                  "Show one item you hold to everyone in the current scene. "
                  "The items you hold are listed in your current situation "
                  "with their numeric ids.",
                  "{\"type\":\"object\",\"properties\":{\"item\":{\"type\":"
                  "\"integer\",\"description\":\"The numeric id of the item, "
                  "as shown after # in your item list\"}},\"required\":["
                  "\"item\"]}") != MANO_OK ||
        push_tool(tools, &count, "give_item",
                  "Give one item you hold to another character in the current "
                  "scene. The items you hold and the characters present are "
                  "listed in your current situation.",
                  "{\"type\":\"object\",\"properties\":{\"item\":{\"type\":"
                  "\"integer\",\"description\":\"The numeric id of the item, "
                  "as shown after # in your item list\"},\"target\":{\"type\":"
                  "\"string\",\"description\":\"The character name of the "
                  "person to give the item to\"}},\"required\":[\"item\","
                  "\"target\"]}") != MANO_OK ||
        push_tool(tools, &count, "drop_item",
                  "Drop one item you hold on the floor of the current scene, "
                  "where anyone there can pick it up.",
                  "{\"type\":\"object\",\"properties\":{\"item\":{\"type\":"
                  "\"integer\",\"description\":\"The numeric id of the item, "
                  "as shown after # in your item list\"}},\"required\":["
                  "\"item\"]}") != MANO_OK ||
        push_tool(tools, &count, "do_nothing",
                  "Stay in the scene, keep the current expression and say "
                  "nothing.",
                  "{\"type\":\"object\",\"properties\":{}}") != MANO_OK) {
        goto fail;
    }

    if (out_count != NULL) {
        *out_count = count;
    }

    return tools;

fail:
    mano_bot_tools_destroy(tools, count);

    return NULL;
}

static bool starts_with_folded(const char *text, size_t size, size_t at,
                               const char *marker) {
    const size_t marker_size = strlen(marker);

    if (at + marker_size > size) {
        return false;
    }

    for (size_t index = 0U; index < marker_size; ++index) {
        const char left = mano_utf8_ascii_lower(text[at + index]);
        const char right = mano_utf8_ascii_lower(marker[index]);

        if (left != right) {
            return false;
        }
    }

    return true;
}

static size_t find_folded(const char *text, size_t size, size_t from,
                          const char *marker) {
    const size_t marker_size = strlen(marker);

    for (size_t at = from; at + marker_size <= size; ++at) {
        if (starts_with_folded(text, size, at, marker)) {
            return at;
        }
    }

    return size;
}

static size_t marker_end(const char *text, size_t size, size_t start) {
    for (size_t at = start; at < size; ++at) {
        if (text[at] == '>') {
            return at + 1U;
        }
    }

    return 0U;
}

static size_t closer_run_end(const char *text, size_t size, size_t from,
                             size_t until) {
    const size_t bound = until < size ? until : size;
    size_t end = size;
    size_t at = find_folded(text, bound, from, "</think");

    while (at < bound) {
        const size_t past = marker_end(text, bound, at);

        if (past == 0U) {
            break;
        }

        end = past;
        at = find_folded(text, bound, at + 1U, "</think");
    }

    return end;
}

mano_bot_content_cleaning_t mano_bot_sanitize_content(const char *content,
                                                      size_t content_size) {
    mano_bot_content_cleaning_t result = {NULL, false};
    const char *source = content != NULL ? content : "";
    const size_t size = content != NULL ? content_size : 0U;
    bot_text_t kept = {0};
    bool stripped = false;
    size_t cursor = 0U;

    while (cursor < size) {
        const size_t open = find_folded(source, size, cursor, "<think");

        if (open == size) {
            const size_t stop = closer_run_end(source, size, cursor, size);

            if (stop == size) {
                bot_text_append(&kept, source + cursor, size - cursor);
                break;
            }

            bot_text_append(&kept, source + stop, size - stop);
            stripped = true;
            break;
        }

        bot_text_append(&kept, source + cursor, open - cursor);
        const size_t open_end = marker_end(source, size, open);

        if (open_end == 0U) {
            stripped = true;
            break;
        }

        const size_t next = find_folded(source, size, open_end, "<think");
        const size_t stop = closer_run_end(source, size, open_end, next);

        if (stop == size) {
            stripped = true;
            break;
        }

        stripped = true;

        if (next == size) {
            bot_text_append(&kept, source + stop, size - stop);
            break;
        }

        cursor = stop;
    }

    size_t start = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(kept.data != NULL ? kept.data : "", kept.size, &start,
                         &length);

    result.text =
        mano_net_str_dup(kept.data != NULL ? kept.data + start : "", length);

    result.stripped = stripped;
    free(kept.data);
    return result;
}

static size_t utf8_valid_end(const char *text, size_t size, size_t limit) {
    const size_t bound = limit < size ? limit : size;
    size_t offset = 0U;

    while (offset < bound) {
        const mano_utf8_codepoint_t step = mano_utf8_decode(text, size, offset);

        if (step.code == 0xFFFDU && step.length <= 1U) {
            break;
        }

        if (offset + step.length > bound) {
            break;
        }

        offset += step.length;
    }

    return offset;
}

bool mano_bot_text_valid_utf8(const char *text, size_t size) {
    if (text == NULL) {
        return size == 0U;
    }

    return utf8_valid_end(text, size, size) == size;
}

size_t mano_bot_utf8_prefix(const char *text, size_t size, size_t limit) {
    if (text == NULL) {
        return 0U;
    }

    return utf8_valid_end(text, size, limit);
}

size_t mano_bot_spoken_text(const char *text, size_t size) {
    if (text == NULL) {
        return 0U;
    }

    return utf8_valid_end(text, size, MANO_NET_CHAT_CAPACITY - 1U);
}

char *mano_bot_transcript_text(const mano_chat_message_t *messages,
                               size_t count) {
    bot_text_t text = {0};
    bool first = true;

    for (size_t index = 0U; index < count; ++index) {
        const mano_chat_message_t *message = &messages[index];
        const char *role = message->role != NULL ? message->role : "";
        const char *content = message->content != NULL ? message->content : "";

        const size_t content_size =
            message->content != NULL ? message->content_size : 0U;

        bot_text_t line = {0};

        if (strcmp(role, "system") == 0) {
            bot_text_lit(&line, "[system] ");
            bot_text_append(&line, content, content_size);
        } else if (strcmp(role, "assistant") == 0) {
            if (message->tool_call_count == 0U) {
                bot_text_lit(&line, "You said: ");
                bot_text_append(&line, content, content_size);
            } else {
                for (size_t call_index = 0U;
                     call_index < message->tool_call_count; ++call_index) {
                    const mano_chat_tool_call_t *call =
                        &message->tool_calls[call_index];

                    if (call_index != 0U) {
                        bot_text_lit(&line, "\n");
                    }

                    bot_text_lit(&line, "You called ");
                    bot_text_cstr(&line, call->name);
                    bot_text_lit(&line, "(");
                    bot_text_cstr(&line, call->arguments);
                    bot_text_lit(&line, ")");
                }
            }
        } else if (strcmp(role, "tool") == 0) {
            bot_text_lit(&line, "Tool result: ");
            bot_text_append(&line, content, content_size);
        } else {
            bot_text_append(&line, content, content_size);
        }

        if (!first) {
            bot_text_lit(&text, "\n");
        }

        first = false;
        bot_text_append(&text, line.data != NULL ? line.data : "", line.size);
        free(line.data);
    }

    return bot_text_take(&text);
}

size_t mano_bot_compression_messages(const mano_chat_message_t *transcript,
                                     size_t count, mano_chat_message_t *out) {
    if (out == NULL) {
        return 0U;
    }

    out[0] = (mano_chat_message_t){
        "system",
        6U,
        "You summarize roleplay conversations. Write a compact third-person "
        "summary that keeps every fact another character would notice: who is "
        "where, what happened, what was said and by whom, in the order it "
        "happened. Keep the language the conversation used.",
        251U,
        NULL,
        0U,
        NULL,
        0U};

    char *text = mano_bot_transcript_text(transcript, count);

    out[1] = (mano_chat_message_t){
        "user", 4U, text, text != NULL ? strlen(text) : 0U, NULL, 0U, NULL, 0U};

    return 2U;
}
