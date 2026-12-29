#include "manotete/game/ui/play_history_measure.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"

#define MANO_PLAY_HISTORY_UTTERANCE_GAP 10.0F

static uint64_t play_hash_chain(const char *text, uint64_t seed) {
    return mano_hash_fnv1a_bytes(text, strlen(text), seed);
}

static uint64_t
play_history_source_hash(const mano_play_history_line_t *entry) {
    uint64_t hash = mano_hash_fnv1a(entry->text != NULL ? entry->text : "");

    hash = play_hash_chain(
        entry->name == NULL || entry->name[0] == '\0' ? "" : "named", hash);

    hash = play_hash_chain(entry->voiced ? "voiced" : "plain", hash);

    hash =
        play_hash_chain(entry->preset_voiced ? "preset" : "synthesized", hash);

    hash = play_hash_chain(entry->bot ? "bot" : "person", hash);

    for (size_t index = 0U; index < entry->utterance_texts.count; ++index) {
        const char *piece = entry->utterance_texts.items[index];
        hash = play_hash_chain(piece != NULL ? piece : "", hash);
    }

    if (entry->utterances.count > 0U) {
        hash = mano_hash_fnv1a_bytes(
            entry->utterances.items,
            entry->utterances.count * sizeof(*entry->utterances.items), hash);
    }

    return hash;
}

static bool play_blocks_grow(mano_play_history_block_list_t *blocks,
                             size_t needed) {
    if (needed <= blocks->capacity) {
        return true;
    }

    size_t next = blocks->capacity != 0U ? blocks->capacity : 4U;

    while (next < needed) {
        next *= 2U;
    }

    mano_play_history_block_t *items =
        realloc(blocks->items, next * sizeof(*items));

    if (items == NULL) {
        return false;
    }

    blocks->items = items;
    blocks->capacity = next;
    return true;
}

static char *play_dup_trimmed(const char *text, size_t size) {
    size_t offset = 0U;
    size_t length = 0U;
    mano_utf8_trim_ascii(text, size, &offset, &length);

    char *copy = malloc(length + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text + offset, length);
    copy[length] = '\0';
    return copy;
}

static void
play_history_layout_entry_release(mano_play_history_layout_entry_t *entry) {
    for (size_t index = 0U; index < entry->blocks.count; ++index) {
        free(entry->blocks.items[index].text);
        free(entry->blocks.items[index].notice);
    }

    free(entry->blocks.items);
    entry->blocks.items = NULL;
    entry->blocks.count = 0U;
    entry->blocks.capacity = 0U;
}

mano_play_history_layout_entry_t mano_play_history_measure_entry(
    const mano_play_history_line_t *entry, mano_frame_t *frame,
    const mano_text_style_t *body_style, const mano_text_style_t *small_style,
    float text_width, const mano_play_history_notices_t *notices) {
    mano_play_history_layout_entry_t measured;
    memset(&measured, 0, sizeof(measured));
    measured.id = entry->id;
    measured.source_hash = play_history_source_hash(entry);

    const bool broadcast = entry->name == NULL || entry->name[0] == '\0';
    const float name_height = broadcast ? 0.0F : MANO_PLAY_HISTORY_NAME_HEIGHT;
    const mano_text_style_t *line_style = broadcast ? small_style : body_style;

    const bool per_utterance =
        entry->voiced && entry->utterance_texts.count > 0U &&
        entry->utterance_texts.count == entry->utterances.count;

    const size_t block_count =
        per_utterance ? entry->utterance_texts.count : 1U;

    if (!play_blocks_grow(&measured.blocks, block_count)) {
        return measured;
    }

    measured.blocks.count = block_count;

    memset(measured.blocks.items, 0,
           block_count * sizeof(*measured.blocks.items));

    for (size_t index = 0U; index < block_count; ++index) {
        mano_play_history_block_t *block = &measured.blocks.items[index];

        const char *source = per_utterance
                                 ? entry->utterance_texts.items[index]
                                 : (entry->text != NULL ? entry->text : "");

        const size_t source_size = strlen(source);
        block->text = malloc(source_size + 1U);

        if (block->text != NULL) {
            memcpy(block->text, source, source_size + 1U);
        }

        if (per_utterance) {
            block->utterance = entry->utterances.items[index];
        }
    }

    if (entry->voiced) {
        if (!entry->preset_voiced) {
            const char *notice =
                entry->bot ? notices->text_voice : notices->voice;

            measured.blocks.items[block_count - 1U].notice =
                play_dup_trimmed(notice, strlen(notice));
        }
    } else if (entry->bot) {
        measured.blocks.items[block_count - 1U].notice =
            play_dup_trimmed(notices->text, strlen(notices->text));
    }

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    float text_height = 0.0F;

    for (size_t index = 0U; index < block_count; ++index) {
        mano_play_history_block_t *block = &measured.blocks.items[index];
        const char *text = block->text != NULL ? block->text : "";

        block->text_height = mano_text_engine_measure_height(
            (mano_text_engine_t *)engine, text, strlen(text), line_style,
            text_width);

        block->height = block->text_height;

        if (block->notice != NULL) {
            const float notice_height = mano_text_engine_measure_height(
                (mano_text_engine_t *)engine, block->notice,
                strlen(block->notice), small_style, text_width);

            block->height += MANO_PLAY_HISTORY_NOTICE_GAP + notice_height;
        }

        block->offset = text_height;
        text_height += block->height;

        if (index + 1U < block_count) {
            text_height += MANO_PLAY_HISTORY_UTTERANCE_GAP;
        }
    }

    measured.entry_height =
        name_height + text_height + MANO_PLAY_HISTORY_ENTRY_GAP;

    return measured;
}

void mano_play_history_measure_refresh(
    const mano_play_room_t *room, mano_frame_t *frame,
    mano_play_history_layout_view_t *layout,
    const mano_text_style_t *body_style, const mano_text_style_t *small_style,
    float text_width, const char *language, size_t language_size,
    const mano_play_history_notices_t *notices) {
    const float scale = mano_frame_metrics_scale(mano_frame_metrics_of(frame));

    if (layout->width != text_width || layout->scale != scale ||
        layout->language_size != language_size ||
        (language_size > 0U &&
         memcmp(layout->language, language, language_size) != 0)) {
        for (size_t index = 0U; index < layout->entries.count; ++index) {
            play_history_layout_entry_release(&layout->entries.items[index]);
        }

        free(layout->language);
        layout->language = NULL;
        layout->language_size = 0U;
        layout->entries.count = 0U;
        layout->width = text_width;
        layout->scale = scale;

        if (language_size > 0U) {
            layout->language = malloc(language_size + 1U);

            if (layout->language != NULL) {
                memcpy(layout->language, language, language_size);
                layout->language[language_size] = '\0';
                layout->language_size = language_size;
            }
        }
    }

    if (layout->revision == room->history_revision &&
        layout->entries.count == room->history.count) {
        return;
    }

    if (layout->entries.count > 0U && room->history.count > 0U &&
        layout->entries.items[0].id != room->history.items[0].id) {
        size_t kept = layout->entries.count;

        for (size_t index = 0U; index < layout->entries.count; ++index) {
            if (layout->entries.items[index].id == room->history.items[0].id) {
                kept = index;
                break;
            }
        }

        for (size_t index = 0U; index < kept; ++index) {
            play_history_layout_entry_release(&layout->entries.items[index]);
        }

        memmove(&layout->entries.items[0], &layout->entries.items[kept],
                (layout->entries.count - kept) *
                    sizeof(*layout->entries.items));

        layout->entries.count -= kept;
    }

    size_t valid = layout->entries.count;

    if (valid > room->history.count) {
        valid = room->history.count;
    }

    for (size_t index = 0U; index < valid; ++index) {
        if (layout->entries.items[index].id != room->history.items[index].id ||
            layout->entries.items[index].source_hash !=
                play_history_source_hash(&room->history.items[index])) {
            for (size_t drop = index; drop < layout->entries.count; ++drop) {
                play_history_layout_entry_release(&layout->entries.items[drop]);
            }

            valid = index;
            layout->entries.count = index;
            break;
        }
    }

    if (layout->entries.count > room->history.count) {
        for (size_t drop = room->history.count; drop < layout->entries.count;
             ++drop) {
            play_history_layout_entry_release(&layout->entries.items[drop]);
        }

        layout->entries.count = room->history.count;
    }

    if (layout->entries.capacity < room->history.count) {
        size_t next =
            layout->entries.capacity != 0U ? layout->entries.capacity : 16U;

        while (next < room->history.count) {
            next *= 2U;
        }

        mano_play_history_layout_entry_t *items = realloc(
            layout->entries.items, next * sizeof(*layout->entries.items));

        if (items == NULL) {
            return;
        }

        layout->entries.items = items;
        layout->entries.capacity = next;
    }

    for (size_t index = valid; index < room->history.count; ++index) {
        layout->entries.items[index] = mano_play_history_measure_entry(
            &room->history.items[index], frame, body_style, small_style,
            text_width, notices);

        ++layout->entries.count;
    }

    layout->revision = room->history_revision;
}

void mano_play_history_layout_release(mano_play_history_layout_view_t *layout) {
    for (size_t index = 0U; index < layout->entries.count; ++index) {
        play_history_layout_entry_release(&layout->entries.items[index]);
    }

    free(layout->entries.items);
    free(layout->language);
    memset(layout, 0, sizeof(*layout));
}
