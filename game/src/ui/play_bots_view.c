#include "manotete/game/ui/play_bots_view.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_shared.h"

static void play_bot_entry_release(mano_bot_view_entry_t *entry) {
    free(entry->speaker);
    free(entry->text);
    entry->speaker = NULL;
    entry->text = NULL;
}

static void play_bot_window_view_release(mano_bot_window_view_t *view) {
    for (size_t index = 0U; index < view->entries.count; ++index) {
        play_bot_entry_release(&view->entries.items[index]);
    }

    free(view->entries.items);
    free(view->rows.items);
    free(view->appear.items);
    memset(view, 0, sizeof(*view));
}

static bool play_array_grow(void **items, size_t *capacity, size_t needed,
                            size_t stride) {
    if (needed <= *capacity) {
        return true;
    }

    size_t next = *capacity != 0U ? *capacity : 8U;

    while (next < needed) {
        next *= 2U;
    }

    void *block = realloc(*items, next * stride);

    if (block == NULL) {
        return false;
    }

    *items = block;
    *capacity = next;
    return true;
}

static bool play_appear_add(mano_bot_appear_list_t *appear, uint32_t ordinal) {
    for (size_t index = 0U; index < appear->count; ++index) {
        if (appear->items[index].ordinal == ordinal) {
            return true;
        }
    }

    if (!play_array_grow((void **)&appear->items, &appear->capacity,
                         appear->count + 1U, sizeof(*appear->items))) {
        return false;
    }

    appear->items[appear->count++] =
        (mano_bot_appear_entry_t){.ordinal = ordinal, .age = 0.0F};

    return true;
}

mano_bot_window_view_t *
mano_play_bots_view_find(mano_play_bots_view_state_t *view,
                         uint32_t player_id) {
    for (size_t index = 0U; index < view->views.count; ++index) {
        if (view->views.items[index].player_id == player_id) {
            return &view->views.items[index].view;
        }
    }

    return NULL;
}

mano_bot_window_view_t *
mano_play_bots_view_at(mano_play_bots_view_state_t *view, uint32_t player_id) {
    mano_bot_window_view_t *found = mano_play_bots_view_find(view, player_id);

    if (found != NULL) {
        return found;
    }

    if (!play_array_grow((void **)&view->views.items, &view->views.capacity,
                         view->views.count + 1U, sizeof(*view->views.items))) {
        return NULL;
    }

    mano_bot_window_view_entry_t *entry =
        &view->views.items[view->views.count++];

    memset(entry, 0, sizeof(*entry));
    entry->player_id = player_id;
    return &entry->view;
}

void mano_play_bots_view_merge_bot_lines(mano_play_bots_view_state_t *view,
                                         const mano_session_context_t *context,
                                         uint32_t player_id, bool ready) {
    if (context == NULL) {
        return;
    }

    mano_bot_window_view_t *bot = mano_play_bots_view_at(view, player_id);

    if (bot == NULL) {
        return;
    }

    const size_t before = bot->entries.count;

    for (size_t index = 0U; index < context->bot_log.count; ++index) {
        const mano_bot_log_entry_t *line = &context->bot_log.items[index];

        if (line->player_id != player_id) {
            continue;
        }

        size_t insert = 0U;

        while (insert < bot->entries.count &&
               bot->entries.items[insert].ordinal < line->ordinal) {
            ++insert;
        }

        if (insert < bot->entries.count &&
            bot->entries.items[insert].ordinal == line->ordinal) {
            continue;
        }

        char *speaker = NULL;
        char *text = NULL;

        const char *speaker_source = line->speaker != NULL ? line->speaker : "";

        speaker = malloc(strlen(speaker_source) + 1U);

        if (speaker != NULL) {
            memcpy(speaker, speaker_source, strlen(speaker_source) + 1U);
        }

        if (line->kind == MANO_BOT_ENTRY_KIND_HEARD) {
            const mano_text_result_t formatted =
                mano_locale_format(mano_locale_instance(), "botsHeardLine",
                                   line->speaker != NULL ? line->speaker : "",
                                   line->text != NULL ? line->text : "");

            if (formatted.status == MANO_OK) {
                text = formatted.text;
            } else {
                free(formatted.text);
            }
        } else {
            const char *source = line->text != NULL ? line->text : "";
            text = malloc(strlen(source) + 1U);

            if (text != NULL) {
                memcpy(text, source, strlen(source) + 1U);
            }
        }

        if (speaker == NULL || text == NULL) {
            free(speaker);
            free(text);
            continue;
        }

        if (ready && bot->newest_seen > 0U &&
            line->ordinal > bot->newest_seen) {
            (void)play_appear_add(&bot->appear, line->ordinal);
        }

        if (!play_array_grow((void **)&bot->entries.items,
                             &bot->entries.capacity, bot->entries.count + 1U,
                             sizeof(*bot->entries.items))) {
            free(speaker);
            free(text);
            continue;
        }

        memmove(&bot->entries.items[insert + 1U], &bot->entries.items[insert],
                (bot->entries.count - insert) * sizeof(*bot->entries.items));

        bot->entries.items[insert] = (mano_bot_view_entry_t){
            .ordinal = line->ordinal,
            .kind = (mano_bot_entry_kind_t)line->kind,
            .speaker = speaker,
            .text = text,
        };

        ++bot->entries.count;

        if (bot->entries.count > MANO_BOTS_VIEW_LIMIT) {
            play_bot_entry_release(&bot->entries.items[0]);

            memmove(&bot->entries.items[0], &bot->entries.items[1],
                    (bot->entries.count - 1U) * sizeof(*bot->entries.items));

            --bot->entries.count;
        }

        bot->layout_valid = false;
        ++bot->entries_revision;
    }

    if (before == 0U && bot->entries.count > 0U) {
        bot->newest_requested = false;
    }
}

void mano_play_bots_view_advance_entry_ages(mano_play_bots_view_state_t *view,
                                            float dt) {
    for (size_t index = 0U; index < view->views.count; ++index) {
        mano_bot_window_view_t *bot = &view->views.items[index].view;
        size_t out = 0U;

        for (size_t age = 0U; age < bot->appear.count; ++age) {
            const float next = bot->appear.items[age].age + dt;

            if (next < MANO_BOTS_APPEAR_SECONDS) {
                bot->appear.items[out++] = (mano_bot_appear_entry_t){
                    .ordinal = bot->appear.items[age].ordinal,
                    .age = next,
                };
            }
        }

        bot->appear.count = out;
    }
}

void mano_play_bots_view_prune_bot_views(mano_play_bots_view_state_t *view,
                                         const mano_session_context_t *context,
                                         bool ready) {
    size_t out = 0U;

    for (size_t index = 0U; index < view->views.count; ++index) {
        const uint32_t id = view->views.items[index].player_id;
        bool present = false;

        if (context != NULL) {
            for (size_t bot = 0U; bot < context->bots.count; ++bot) {
                if (context->bots.items[bot].player_id == id) {
                    present = true;
                    break;
                }
            }
        }

        if (present) {
            mano_play_bots_view_merge_bot_lines(view, context, id, ready);
            view->views.items[out++] = view->views.items[index];
        } else {
            play_bot_window_view_release(&view->views.items[index].view);
        }
    }

    view->views.count = out;
}

mano_bot_info_t *
mano_play_bots_view_select_bot(mano_play_bots_view_state_t *view,
                               const mano_session_context_t *context) {
    if (context == NULL) {
        return NULL;
    }

    size_t found = context->bots.count;

    for (size_t index = 0U; index < context->bots.count; ++index) {
        if (context->bots.items[index].player_id == view->selected) {
            found = index;
            break;
        }
    }

    if (found == context->bots.count) {
        view->selected =
            context->bots.count == 0U ? 0U : context->bots.items[0].player_id;

        found = context->bots.count == 0U ? context->bots.count : 0U;
    }

    if (found == context->bots.count) {
        return NULL;
    }

    return &context->bots.items[found];
}

void mano_play_bots_view_load_newest_page(mano_play_bots_view_state_t *view,
                                          const mano_play_room_driver_t *driver,
                                          mano_bot_info_t *bot) {
    if (bot == NULL) {
        return;
    }

    mano_bot_window_view_t *pane = mano_play_bots_view_at(view, view->selected);

    if (pane == NULL) {
        return;
    }

    if (pane->entries.count == 0U && !pane->newest_requested) {
        pane->newest_requested = true;

        if (driver != NULL) {
            const mano_play_bot_history_ref_t request = {
                .player_id = view->selected,
                .ordinal = MANO_BOTS_NO_ORDINAL,
            };

            mano_play_room_driver_request_bot_history(driver, &request);
        }
    }

    bot->log_complete =
        pane->entries.count > 0U && pane->entries.items[0].ordinal == 1U;
}

void mano_play_bots_view_state_release(mano_play_bots_view_state_t *view) {
    for (size_t index = 0U; index < view->views.count; ++index) {
        play_bot_window_view_release(&view->views.items[index].view);
    }

    free(view->views.items);
    memset(view, 0, sizeof(*view));
}
