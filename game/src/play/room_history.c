#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_panel.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/play/voice_rules.h"

#define ROOM_TEXT_LIMIT (8U * MANO_NET_CHAT_CAPACITY)
#define ROOM_LINE_LIMIT 96U
#define REPLACEMENT_TEXT "\xEF\xBF\xBD"

static bool invisible_code(uint32_t code) {
    if (code < 0x20U || (code >= 0x7FU && code <= 0x9FU)) {
        return true;
    }

    return (code >= 0x200BU && code <= 0x200FU) ||
           (code >= 0x202AU && code <= 0x202EU) ||
           (code >= 0x2060U && code <= 0x2064U) || code == 0xFEFFU;
}

static bool break_code(uint32_t code) {
    return code == 0x0DU || code == 0x2028U || code == 0x2029U;
}

static mano_text_result_t owned_text(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return (mano_text_result_t){MANO_OK, copy};
}

mano_text_result_t mano_play_sanitize_room_text(const char *text,
                                                size_t text_size) {
    if (text == NULL && text_size != 0U) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    char out[ROOM_TEXT_LIMIT + 1U];
    size_t out_size = 0U;
    size_t offset = 0U;
    size_t line = 0U;

    while (offset < text_size && out_size < ROOM_TEXT_LIMIT) {
        const mano_utf8_codepoint_t unit =
            mano_utf8_decode(text, text_size, offset);

        const uint32_t code = unit.code;

        offset += unit.length;

        if (code == 0x0AU || break_code(code)) {
            // Every break shape folds into a single line feed: a run of them
            // would stack empty rows in the history and blank pages in the
            // dialog box.
            if (out_size != 0U && out[out_size - 1U] != '\n') {
                out[out_size++] = '\n';
                line = 0U;
            }

            continue;
        }

        // A tab still separates what it joins, so it survives as a space.
        if (code == 0x09U) {
            out[out_size++] = ' ';
            ++line;
            continue;
        }

        if (invisible_code(code)) {
            continue;
        }

        if (out_size + unit.length > ROOM_TEXT_LIMIT) {
            break;
        }

        if (line >= ROOM_LINE_LIMIT) {
            out[out_size++] = '\n';
            line = 0U;
        }

        if (code == 0xFFFDU && unit.length == 1U) {
            memcpy(out + out_size, REPLACEMENT_TEXT, 3U);
            out_size += 3U;
        } else {
            memcpy(out + out_size, text + offset - unit.length, unit.length);
            out_size += unit.length;
        }

        ++line;
    }

    // The reveal counts a line feed as more characters to type out, so padding
    // left at the end is dropped instead of animated.
    while (out_size != 0U && out[out_size - 1U] == '\n') {
        --out_size;
    }

    return owned_text(out, out_size);
}

void mano_play_player_color_of(const mano_play_player_t *target,
                               uint8_t out_color[3]) {
    if (target == NULL) {
        memset(out_color, 0, 3U);
        return;
    }

    size_t wire_size = 0U;

    const char *wire_id = mano_wire_text(target->info.character_id,
                                         MANO_NET_ID_CAPACITY, &wire_size);

    if (!target->character.loaded || target->character.id == NULL ||
        wire_size != strlen(target->character.id) ||
        memcmp(wire_id, target->character.id, wire_size) != 0) {
        memcpy(out_color, target->info.color, 3U);
        return;
    }

    memcpy(out_color, target->character.color, 3U);
}

mano_text_result_t mano_play_player_name_of(const mano_play_player_t *target) {
    if (target == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    size_t wire_size = 0U;

    const char *wire_id = mano_wire_text(target->info.character_id,
                                         MANO_NET_ID_CAPACITY, &wire_size);

    if (!target->character.loaded || target->character.id == NULL ||
        wire_size != strlen(target->character.id) ||
        memcmp(wire_id, target->character.id, wire_size) != 0) {
        const char *wire_name = mano_wire_text(
            target->info.character_name, MANO_NET_NAME_CAPACITY, &wire_size);

        return mano_play_sanitize_room_text(wire_name, wire_size);
    }

    return mano_play_sanitize_room_text(
        target->character.name,
        target->character.name != NULL ? strlen(target->character.name) : 0U);
}

mano_text_result_t mano_play_player_name(const mano_play_player_t *speaker) {
    return mano_play_player_name_of(speaker);
}

void mano_play_player_color(const mano_play_player_t *speaker,
                            uint8_t out_color[3]) {
    mano_play_player_color_of(speaker, out_color);
}

mano_status_t mano_play_room_append_history(mano_play_room_t *room,
                                            const mano_play_player_t *speaker,
                                            const char *text, size_t text_size,
                                            bool distant, uint32_t utterance,
                                            bool preset_voiced) {
    if (room == NULL || speaker == NULL || text == NULL || text_size == 0U) {
        return MANO_ERR_INVALID;
    }

    const bool voiced = utterance != 0U;

    if (room->history.count > 0U) {
        mano_play_history_line_t *last =
            &room->history.items[room->history.count - 1U];

        if (last->speaker == speaker->info.id && last->distant == distant &&
            last->voiced == voiced && last->preset_voiced == preset_voiced &&
            mano_play_room_history_panel_append_merged_line(
                last, text, text_size) == MANO_OK) {
            if (voiced) {
                (void)mano_play_uint32_list_push(&last->utterances, utterance);

                (void)mano_play_text_list_push(&last->utterance_texts, text,
                                               text_size);
            }

            mano_play_room_history_panel_bump_revision(room);
            return MANO_OK;
        }
    }

    mano_play_history_line_t entry = {0};
    entry.id = room->history_next_id++;
    entry.speaker = speaker->info.id;
    entry.bot = speaker->info.bot != 0;
    entry.voiced = voiced;
    entry.preset_voiced = preset_voiced;
    entry.distant = distant;

    const mano_text_result_t name = mano_play_player_name_of(speaker);

    if (name.status != MANO_OK) {
        return name.status;
    }

    entry.name = name.text;
    mano_play_player_color_of(speaker, entry.color);

    const mano_status_t status =
        mano_play_set_text(&entry.text, text, text_size);

    if (status != MANO_OK) {
        mano_play_history_line_destroy(&entry);
        return status;
    }

    if (voiced) {
        (void)mano_play_uint32_list_push(&entry.utterances, utterance);
        (void)mano_play_text_list_push(&entry.utterance_texts, text, text_size);
    }

    const mano_status_t pushed =
        mano_play_room_history_panel_push_entry(room, &entry);

    mano_play_history_line_destroy(&entry);
    return pushed;
}

mano_status_t mano_play_room_handle_broadcast(mano_play_room_t *room,
                                              const char *text,
                                              size_t text_size) {
    return mano_play_room_push_system_line(room, text, text_size);
}

mano_status_t mano_play_room_push_system_line(mano_play_room_t *room,
                                              const char *text,
                                              size_t text_size) {
    if (room == NULL || (text == NULL && text_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    const mano_text_result_t utterance =
        mano_play_sanitize_room_text(text, text_size);

    if (utterance.status != MANO_OK) {
        return utterance.status;
    }

    if (utterance.text == NULL || utterance.text[0] == '\0') {
        free(utterance.text);
        return MANO_OK;
    }

    // A line with no speaker shows bare text in every scene without an
    // audibility check, and the standing group stays as the last utterance
    // left it.
    (void)mano_play_set_text(&room->dialog_speaker_name, NULL, 0U);
    memset(room->dialog_color, 0, sizeof(room->dialog_color));

    (void)mano_play_set_text(&room->dialog_text, utterance.text,
                             strlen(utterance.text));

    ++room->dialog_generation;
    room->dialog_active = true;
    room->dialog_voice = false;
    room->dialog_bot = false;
    room->dialog_preset_voiced = false;

    // Each system line keeps its own history entry: a merge would pretend a
    // speaker repeated itself.
    mano_play_history_line_t entry = {0};
    entry.id = room->history_next_id++;
    entry.text = utterance.text;

    const mano_status_t status =
        mano_play_room_history_panel_push_entry(room, &entry);

    free(entry.text);
    return status;
}

mano_status_t
mano_play_room_apply_script_line(mano_play_room_t *room,
                                 const mano_play_script_line_t *line) {
    if (room == NULL || line == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_text_result_t utterance = mano_play_sanitize_room_text(
        line->text, line->text != NULL ? strlen(line->text) : 0U);

    const mano_text_result_t speaker = mano_play_sanitize_room_text(
        line->name, line->name != NULL ? strlen(line->name) : 0U);

    if (utterance.status != MANO_OK || speaker.status != MANO_OK) {
        free(utterance.text);
        free(speaker.text);
        return utterance.status != MANO_OK ? utterance.status : speaker.status;
    }

    // The script line is copied into the stage with its own owned texts.
    mano_play_script_line_t staged = *line;
    staged.text = NULL;
    staged.name = NULL;
    staged.background = NULL;
    staged.actors.items = NULL;
    staged.actors.count = 0;
    staged.actors.capacity = 0;

    (void)mano_play_set_text(&staged.background, line->background,
                             line->background != NULL ? strlen(line->background)
                                                      : 0U);

    (void)mano_play_set_text(&staged.name, speaker.text,
                             speaker.text != NULL ? strlen(speaker.text) : 0U);

    (void)mano_play_set_text(&staged.text, utterance.text,
                             utterance.text != NULL ? strlen(utterance.text)
                                                    : 0U);

    for (size_t i = 0; i < line->actors.count; ++i) {
        const mano_play_script_actor_t *from = &line->actors.items[i];

        if (staged.actors.count == staged.actors.capacity) {
            const size_t capacity =
                staged.actors.capacity == 0U ? 4U : staged.actors.capacity * 2U;

            mano_play_script_actor_t *items =
                realloc(staged.actors.items,
                        capacity * sizeof(mano_play_script_actor_t));

            if (items == NULL) {
                continue;
            }

            staged.actors.items = items;
            staged.actors.capacity = capacity;
        }

        mano_play_script_actor_t *to =
            &staged.actors.items[staged.actors.count++];

        *to = *from;
        to->sprite = NULL;

        (void)mano_play_set_text(&to->sprite, from->sprite,
                                 from->sprite != NULL ? strlen(from->sprite)
                                                      : 0U);
    }

    for (size_t i = 0; i < room->script.line.actors.count; ++i) {
        free(room->script.line.actors.items[i].sprite);
    }

    free(room->script.line.actors.items);
    free(room->script.line.background);
    free(room->script.line.name);
    free(room->script.line.text);
    room->script.line = staged;
    room->script.total_lines = line->total_lines;
    ++room->script.line_generation;

    // A script line carries its own speaker identity, so it shows in the
    // dialog of every scene without an audibility check and never becomes a
    // standing group.
    (void)mano_play_set_text(&room->dialog_speaker_name, speaker.text,
                             speaker.text != NULL ? strlen(speaker.text) : 0U);

    memcpy(room->dialog_color, line->color, sizeof(room->dialog_color));

    (void)mano_play_set_text(&room->dialog_text, utterance.text,
                             utterance.text != NULL ? strlen(utterance.text)
                                                    : 0U);

    ++room->dialog_generation;
    room->dialog_active = true;
    room->dialog_voice = line->utterance != 0U;
    room->dialog_bot = false;
    room->dialog_preset_voiced = line->preset_voiced;

    mano_play_history_line_t entry = {0};
    entry.id = room->history_next_id++;
    entry.name = speaker.text;
    memcpy(entry.color, line->color, sizeof(entry.color));
    entry.text = utterance.text;
    entry.voiced = line->voiced;
    entry.preset_voiced = line->preset_voiced;

    if (line->utterance != 0U) {
        (void)mano_play_uint32_list_push(&entry.utterances, line->utterance);

        (void)mano_play_text_list_push(
            &entry.utterance_texts, utterance.text,
            utterance.text != NULL ? strlen(utterance.text) : 0U);
    }

    const mano_status_t status =
        mano_play_room_history_panel_push_entry(room, &entry);

    free(entry.name);
    free(entry.text);
    return status;
}

mano_status_t
mano_play_room_restore_history(mano_play_room_t *room,
                               const mano_message_history_line_t *lines,
                               size_t count) {
    if (room == NULL || (lines == NULL && count != 0U)) {
        return MANO_ERR_INVALID;
    }

    bool changed = false;
    bool pushed = false;
    mano_status_t status = MANO_OK;

    for (size_t i = 0; i < count; ++i) {
        const mano_message_history_line_t *line = &lines[i];
        size_t text_size = 0U;

        const char *wire_text =
            mano_wire_text(line->text, MANO_NET_CHAT_CAPACITY, &text_size);

        const mano_text_result_t clean =
            mano_play_sanitize_room_text(wire_text, text_size);

        if (clean.status != MANO_OK) {
            status = clean.status;
            break;
        }

        if (clean.text == NULL || clean.text[0] == '\0') {
            free(clean.text);
            continue;
        }

        size_t name_size = 0U;

        const char *wire_name =
            mano_wire_text(line->name, MANO_NET_NAME_CAPACITY, &name_size);

        const mano_text_result_t name =
            mano_play_sanitize_room_text(wire_name, name_size);

        if (name.status != MANO_OK) {
            free(clean.text);
            status = name.status;
            break;
        }

        const bool voiced = line->voiced != 0;
        const bool preset_voiced = line->preset_voiced != 0;

        if (room->history.count > 0U) {
            mano_play_history_line_t *last =
                &room->history.items[room->history.count - 1U];

            if (last->name != NULL && name.text != NULL &&
                strcmp(last->name, name.text) == 0 &&
                last->bot == (line->bot != 0) && last->voiced == voiced &&
                last->preset_voiced == preset_voiced &&
                last->utterances.count == 0U &&
                mano_play_room_history_panel_append_merged_line(
                    last, clean.text, strlen(clean.text)) == MANO_OK) {
                changed = true;
                free(name.text);
                free(clean.text);
                continue;
            }
        }

        mano_play_history_line_t entry = {0};
        entry.id = room->history_next_id++;
        entry.name = name.text;
        entry.text = clean.text;
        memcpy(entry.color, line->color, sizeof(entry.color));
        entry.bot = line->bot != 0;
        entry.voiced = voiced;
        entry.preset_voiced = preset_voiced;

        const mano_status_t push =
            mano_play_room_history_panel_push_entry(room, &entry);

        free(entry.name);
        free(entry.text);

        if (push != MANO_OK) {
            status = push;
            break;
        }

        changed = true;
        pushed = true;
    }

    if (changed && !pushed) {
        mano_play_room_history_panel_bump_revision(room);
    }

    return status;
}
