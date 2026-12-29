#include "manotete/game/play/room_history_panel.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/game/net/protocol_core.h"
#include "manotete/game/play/room_runtime.h"

static bool grow(void **items, size_t *capacity, size_t element_size) {
    const size_t next = *capacity == 0U ? 8U : *capacity * 2U;
    void *block = realloc(*items, next * element_size);

    if (block == NULL) {
        return false;
    }

    *items = block;
    *capacity = next;
    return true;
}

void mano_play_history_line_destroy(mano_play_history_line_t *line) {
    if (line == NULL) {
        return;
    }

    free(line->name);
    free(line->text);
    line->name = NULL;
    line->text = NULL;
    mano_play_text_list_destroy(&line->utterance_texts);
    free(line->utterances.items);
    line->utterances.items = NULL;
    line->utterances.count = 0;
    line->utterances.capacity = 0;
}

void mano_play_notice_destroy(mano_play_notice_t *notice) {
    if (notice == NULL) {
        return;
    }

    free(notice->text);
    notice->text = NULL;
}

void mano_play_room_history_panel_clear(mano_play_room_t *room) {
    if (room == NULL) {
        return;
    }

    for (size_t i = 0; i < room->history.count; ++i) {
        mano_play_history_line_destroy(&room->history.items[i]);
    }

    free(room->history.items);
    room->history.items = NULL;
    room->history.count = 0;
    room->history.capacity = 0;

    for (size_t i = 0; i < room->notices.count; ++i) {
        mano_play_notice_destroy(&room->notices.items[i]);
    }

    free(room->notices.items);
    room->notices.items = NULL;
    room->notices.count = 0;
    room->notices.capacity = 0;
}

void mano_play_room_history_panel_bump_revision(mano_play_room_t *room) {
    if (room == NULL) {
        return;
    }

    if (room->next_history_revision == 0ULL) {
        room->next_history_revision = (uint64_t)SDL_GetTicksNS();
    }

    room->history_revision = room->next_history_revision++;
}

bool mano_play_room_history_panel_append_merged_line(
    mano_play_history_line_t *line, const char *text, size_t text_size) {
    if (line == NULL || line->text == NULL ||
        (text == NULL && text_size != 0U)) {
        return false;
    }

    const size_t current = strlen(line->text);

    if (current + text_size + 1U >= MANO_NET_CHAT_CAPACITY) {
        return false;
    }

    char *merged = malloc(current + text_size + 2U);

    if (merged == NULL) {
        return false;
    }

    memcpy(merged, line->text, current);
    merged[current] = '\n';

    if (text_size != 0U) {
        memcpy(merged + current + 1U, text, text_size);
    }

    merged[current + text_size + 1U] = '\0';
    free(line->text);
    line->text = merged;
    return true;
}

mano_status_t
mano_play_room_history_panel_push_entry(mano_play_room_t *room,
                                        const mano_play_history_line_t *entry) {
    if (room == NULL || entry == NULL) {
        return MANO_ERR_INVALID;
    }

    if (room->history.count >= MANO_PLAY_HISTORY_LIMIT) {
        mano_play_history_line_destroy(&room->history.items[0]);

        memmove(&room->history.items[0], &room->history.items[1],
                (room->history.count - 1U) * sizeof(mano_play_history_line_t));

        --room->history.count;
    }

    if (room->history.count == room->history.capacity &&
        !grow((void **)&room->history.items, &room->history.capacity,
              sizeof(mano_play_history_line_t))) {
        return MANO_ERR_ALLOC;
    }

    mano_play_history_line_t copy = *entry;
    copy.utterances.items = NULL;
    copy.utterances.count = 0;
    copy.utterances.capacity = 0;
    copy.utterance_texts = (mano_play_text_list_t){0};

    copy.name = NULL;
    copy.text = NULL;

    (void)mano_play_set_text(&copy.name, entry->name,
                             entry->name != NULL ? strlen(entry->name) : 0U);

    (void)mano_play_set_text(&copy.text, entry->text,
                             entry->text != NULL ? strlen(entry->text) : 0U);

    for (size_t i = 0; i < entry->utterances.count; ++i) {
        (void)mano_play_uint32_list_push(&copy.utterances,
                                         entry->utterances.items[i]);
    }

    for (size_t i = 0; i < entry->utterance_texts.count; ++i) {
        const char *piece = entry->utterance_texts.items[i];

        (void)mano_play_text_list_push(&copy.utterance_texts, piece,
                                       piece != NULL ? strlen(piece) : 0U);
    }

    room->history.items[room->history.count++] = copy;
    mano_play_room_history_panel_bump_revision(room);
    return MANO_OK;
}
