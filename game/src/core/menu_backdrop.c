#include "manotete/game/core/menu_backdrop.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/game/core/text_list.h"

#define MANO_MENU_COVER_SPEED 4.0F

typedef struct mano_backdrop_slot {
    void *handle;
    char *directory;
} mano_backdrop_slot_t;

struct mano_menu_backdrop {
    const mano_game_hooks_t *hooks;
    mano_screen_router_t *router;
    mano_backdrop_slot_t current;
    mano_backdrop_slot_t next;
    mano_text_list_t queue;
    mano_text_list_t failed;
    char *directory;
    bool started;
    bool cleanup_pending;
    uint64_t random_state;
};

typedef struct {
    const char *directory;
    size_t directory_size;
    bool playable;
    bool found;
} backdrop_lookup_t;

typedef struct {
    const mano_text_list_t *failed;
    const char *current_directory;
    size_t current_directory_size;
    mano_text_list_t *candidates;
    bool another;
} backdrop_collect_t;

static char *copy_text(const char *text, size_t size) {
    char *copy;

    if (text == NULL || size == 0U) {
        return NULL;
    }

    copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';
    return copy;
}

static void set_directory(char **slot, const char *text, size_t size) {
    char *copy = copy_text(text, size);
    free(*slot);
    *slot = copy;
}

static void slot_destroy(mano_menu_backdrop_t *backdrop,
                         mano_backdrop_slot_t *slot) {
    if (slot->handle != NULL && backdrop->hooks != NULL &&
        backdrop->hooks->menu_background_destroy != NULL) {
        backdrop->hooks->menu_background_destroy(backdrop->hooks->user,
                                                 slot->handle);
    }

    free(slot->directory);
    slot->handle = NULL;
    slot->directory = NULL;
}

static void lookup_visitor(const char *directory, size_t directory_size,
                           bool playable, void *user) {
    backdrop_lookup_t *lookup = user;

    if (!playable || lookup->found) {
        return;
    }

    if (directory_size == lookup->directory_size &&
        memcmp(directory, lookup->directory, directory_size) == 0) {
        lookup->found = true;
    }
}

static bool path_playable(const mano_menu_backdrop_t *backdrop,
                          const char *directory) {
    backdrop_lookup_t lookup;

    if (backdrop->hooks == NULL || backdrop->hooks->library_entries == NULL ||
        directory == NULL) {
        return false;
    }

    lookup.directory = directory;
    lookup.directory_size = strlen(directory);
    lookup.playable = true;
    lookup.found = false;

    backdrop->hooks->library_entries(backdrop->hooks->user, lookup_visitor,
                                     &lookup);

    return lookup.found;
}

static void collect_visitor(const char *directory, size_t directory_size,
                            bool playable, void *user) {
    backdrop_collect_t *collect = user;

    if (!playable) {
        return;
    }

    if (mano_text_list_contains(collect->failed, directory, directory_size)) {
        return;
    }

    if (collect->current_directory != NULL &&
        (directory_size != collect->current_directory_size ||
         memcmp(directory, collect->current_directory, directory_size) != 0)) {
        collect->another = true;
    }

    (void)mano_text_list_push(collect->candidates, directory, directory_size);
}

static void refresh_queue(mano_menu_backdrop_t *backdrop) {
    mano_text_list_t candidates;
    backdrop_collect_t collect;
    size_t index;

    mano_text_list_clear(&backdrop->queue);

    if (backdrop->hooks == NULL || backdrop->hooks->library_entries == NULL) {
        return;
    }

    mano_text_list_init(&candidates);
    collect.failed = &backdrop->failed;
    collect.current_directory = backdrop->directory;

    collect.current_directory_size =
        backdrop->directory == NULL ? 0U : strlen(backdrop->directory);

    collect.candidates = &candidates;
    collect.another = false;

    backdrop->hooks->library_entries(backdrop->hooks->user, collect_visitor,
                                     &collect);

    for (index = 0U; index < candidates.count; ++index) {
        if (collect.another && backdrop->directory != NULL &&
            strcmp(candidates.items[index], backdrop->directory) == 0) {
            continue;
        }

        (void)mano_text_list_push(&backdrop->queue, candidates.items[index],
                                  strlen(candidates.items[index]));
    }

    mano_text_list_destroy(&candidates);
}

static void prune_queue(mano_menu_backdrop_t *backdrop) {
    size_t index = 0U;

    while (index < backdrop->queue.count) {
        if (backdrop->directory != NULL &&
            strcmp(backdrop->queue.items[index], backdrop->directory) == 0) {
            ++index;
            continue;
        }

        if (!path_playable(backdrop, backdrop->queue.items[index])) {
            mano_text_list_remove_at(&backdrop->queue, index);
            continue;
        }

        ++index;
    }
}

static void release_vanished_backdrop(mano_menu_backdrop_t *backdrop) {
    slot_destroy(backdrop, &backdrop->next);
    slot_destroy(backdrop, &backdrop->current);
    set_directory(&backdrop->directory, NULL, 0U);

    if (backdrop->router != NULL && mano_screen_router_current_screen(
                                        backdrop->router) == MANO_SCREEN_MENU) {
        mano_screen_router_set_cover(backdrop->router, 1.0F);
    }
}

static void drop_failed_background(mano_menu_backdrop_t *backdrop) {
    const char *directory = backdrop->current.directory;

    if (directory != NULL) {
        (void)mano_text_list_push(&backdrop->failed, directory,
                                  strlen(directory));

        mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                              "logRecordingBackgroundFailed", directory);
    }

    slot_destroy(backdrop, &backdrop->current);
    set_directory(&backdrop->directory, NULL, 0U);

    if (backdrop->router != NULL && mano_screen_router_current_screen(
                                        backdrop->router) == MANO_SCREEN_MENU) {
        mano_screen_router_set_cover(backdrop->router, 1.0F);
    }
}

static bool create_slot(mano_menu_backdrop_t *backdrop,
                        mano_backdrop_slot_t *slot, const char *directory) {
    if (backdrop->hooks == NULL ||
        backdrop->hooks->menu_background_create == NULL) {
        return false;
    }

    slot->handle = backdrop->hooks->menu_background_create(
        backdrop->hooks->user, directory, strlen(directory));

    if (slot->handle == NULL) {
        return false;
    }

    slot->directory = copy_text(directory, strlen(directory));

    if (slot->directory == NULL) {
        slot_destroy(backdrop, slot);
        return false;
    }

    return true;
}

static bool take_queued_recording(mano_menu_backdrop_t *backdrop,
                                  char **out_directory) {
    char *directory;
    size_t index;
    size_t attempts;

    for (attempts = 0U; attempts < 2U; ++attempts) {
        if (backdrop->queue.count == 0U) {
            refresh_queue(backdrop);

            if (backdrop->queue.count == 0U) {
                return false;
            }
        }

        while (backdrop->queue.count != 0U) {
            index =
                mano_menu_backdrop_pick_random(backdrop, backdrop->queue.count);

            directory = copy_text(backdrop->queue.items[index],
                                  strlen(backdrop->queue.items[index]));

            mano_text_list_remove_at(&backdrop->queue, index);

            if (directory == NULL) {
                return false;
            }

            if (path_playable(backdrop, directory)) {
                *out_directory = directory;
                return true;
            }

            free(directory);
        }
    }

    return false;
}

static void protected_recordings(const mano_menu_backdrop_t *backdrop,
                                 mano_text_list_t *protected_paths) {
    if (backdrop->directory != NULL) {
        (void)mano_text_list_push(protected_paths, backdrop->directory,
                                  strlen(backdrop->directory));
    }

    if (backdrop->hooks != NULL &&
        backdrop->hooks->playback_directory != NULL) {
        const char *playing =
            backdrop->hooks->playback_directory(backdrop->hooks->user);

        if (playing != NULL && playing[0] != '\0') {
            (void)mano_text_list_push(protected_paths, playing,
                                      strlen(playing));
        }
    }
}

static void queue_short_sweep(const mano_menu_backdrop_t *backdrop) {
    mano_text_list_t protected_paths;

    if (backdrop->hooks == NULL ||
        backdrop->hooks->library_prune_short == NULL) {
        return;
    }

    mano_text_list_init(&protected_paths);
    protected_recordings(backdrop, &protected_paths);

    backdrop->hooks->library_prune_short(backdrop->hooks->user,
                                         &protected_paths);

    mano_text_list_destroy(&protected_paths);
}

static void sync_library(mano_menu_backdrop_t *backdrop) {
    if (!backdrop->started || backdrop->hooks == NULL ||
        backdrop->hooks->library_busy == NULL ||
        backdrop->hooks->library_busy(backdrop->hooks->user)) {
        return;
    }

    prune_queue(backdrop);

    if (backdrop->next.directory != NULL &&
        !path_playable(backdrop, backdrop->next.directory)) {
        slot_destroy(backdrop, &backdrop->next);
    }

    if (backdrop->directory == NULL ||
        path_playable(backdrop, backdrop->directory)) {
        return;
    }

    release_vanished_backdrop(backdrop);
}

static void begin_menu_background(mano_menu_backdrop_t *backdrop, float delta) {
    char *directory = NULL;

    if (!backdrop->started || backdrop->current.handle != NULL ||
        (backdrop->hooks != NULL && backdrop->hooks->library_busy != NULL &&
         backdrop->hooks->library_busy(backdrop->hooks->user)) ||
        backdrop->cleanup_pending) {
        return;
    }

    if (take_queued_recording(backdrop, &directory)) {
        if (create_slot(backdrop, &backdrop->current, directory)) {
            set_directory(&backdrop->directory, directory, strlen(directory));
        }

        free(directory);
    } else if (backdrop->router != NULL &&
               mano_screen_router_current_screen(backdrop->router) ==
                   MANO_SCREEN_MENU) {
        mano_screen_router_approach_cover(backdrop->router, 0.0F,
                                          MANO_MENU_COVER_SPEED, delta);
    }
}

static void advance_menu_background(mano_menu_backdrop_t *backdrop) {
    bool ready = false;
    bool failed = false;
    bool ended = false;
    char *directory = NULL;

    if (backdrop->next.handle == NULL) {
        if (take_queued_recording(backdrop, &directory)) {
            if (!create_slot(backdrop, &backdrop->next, directory)) {
                (void)mano_text_list_push(&backdrop->failed, directory,
                                          strlen(directory));
            }

            free(directory);
        } else {
            release_vanished_backdrop(backdrop);
        }

        return;
    }

    if (backdrop->hooks != NULL &&
        backdrop->hooks->menu_background_update != NULL) {
        backdrop->hooks->menu_background_update(backdrop->hooks->user,
                                                backdrop->next.handle, &ready,
                                                &failed, &ended);
    }

    if (ready) {
        slot_destroy(backdrop, &backdrop->current);
        backdrop->current = backdrop->next;
        memset(&backdrop->next, 0, sizeof(backdrop->next));

        set_directory(&backdrop->directory, backdrop->current.directory,
                      backdrop->current.directory == NULL
                          ? 0U
                          : strlen(backdrop->current.directory));

        mano_text_list_destroy(&backdrop->failed);
        return;
    }

    if (failed) {
        if (backdrop->next.directory != NULL) {
            (void)mano_text_list_push(&backdrop->failed,
                                      backdrop->next.directory,
                                      strlen(backdrop->next.directory));
        }

        slot_destroy(backdrop, &backdrop->next);
    }
}

mano_menu_backdrop_t *mano_menu_backdrop_create(const mano_game_hooks_t *hooks,
                                                mano_screen_router_t *router) {
    mano_menu_backdrop_t *backdrop = calloc(1U, sizeof(*backdrop));

    if (backdrop == NULL) {
        return NULL;
    }

    backdrop->hooks = hooks;
    backdrop->router = router;
    backdrop->random_state = SDL_GetTicksNS() ^ (uint64_t)(uintptr_t)backdrop;

    if (backdrop->random_state == 0U) {
        backdrop->random_state = 0x9E3779B97F4A7C15ULL;
    }

    mano_text_list_init(&backdrop->queue);
    mano_text_list_init(&backdrop->failed);
    return backdrop;
}

void mano_menu_backdrop_destroy(mano_menu_backdrop_t *backdrop) {
    if (backdrop == NULL) {
        return;
    }

    slot_destroy(backdrop, &backdrop->next);
    slot_destroy(backdrop, &backdrop->current);
    mano_text_list_destroy(&backdrop->queue);
    mano_text_list_destroy(&backdrop->failed);
    free(backdrop->directory);
    free(backdrop);
}

void mano_menu_backdrop_refresh(mano_menu_backdrop_t *backdrop) {
    bool finalizing;

    if (backdrop == NULL) {
        return;
    }

    finalizing = backdrop->hooks != NULL &&
                 backdrop->hooks->recorder_active != NULL &&
                 backdrop->hooks->recorder_active(backdrop->hooks->user);

    if (finalizing) {
        backdrop->cleanup_pending = true;
    } else {
        queue_short_sweep(backdrop);
    }

    if (backdrop->started) {
        return;
    }

    backdrop->started = true;
    mano_text_list_destroy(&backdrop->failed);

    if (backdrop->router != NULL) {
        mano_screen_router_set_cover(backdrop->router, 1.0F);
    }

    if (backdrop->hooks != NULL && !finalizing &&
        backdrop->hooks->library_refresh != NULL) {
        backdrop->hooks->library_refresh(backdrop->hooks->user);
    }

    sync_library(backdrop);
}

void mano_menu_backdrop_update(mano_menu_backdrop_t *backdrop, float delta) {
    bool ready = false;
    bool failed = false;
    bool ended = false;
    bool menu_visible;

    if (backdrop == NULL) {
        return;
    }

    if (backdrop->hooks != NULL && backdrop->hooks->library_update != NULL) {
        backdrop->hooks->library_update(backdrop->hooks->user);
    }

    sync_library(backdrop);

    menu_visible =
        backdrop->router != NULL &&
        mano_screen_router_current_screen(backdrop->router) == MANO_SCREEN_MENU;

    if (!menu_visible && backdrop->router != NULL) {
        mano_screen_router_approach_cover(backdrop->router, 0.0F,
                                          MANO_MENU_COVER_SPEED, delta);
    }

    begin_menu_background(backdrop, delta);

    if (backdrop->current.handle == NULL) {
        return;
    }

    if (backdrop->hooks != NULL &&
        backdrop->hooks->menu_background_update != NULL) {
        backdrop->hooks->menu_background_update(backdrop->hooks->user,
                                                backdrop->current.handle,
                                                &ready, &failed, &ended);
    }

    if (failed) {
        drop_failed_background(backdrop);
        return;
    }

    if (ready && menu_visible && backdrop->router != NULL) {
        mano_screen_router_approach_cover(backdrop->router, 0.0F,
                                          MANO_MENU_COVER_SPEED, delta);
    }

    if (ended) {
        advance_menu_background(backdrop);
    }
}

void mano_menu_backdrop_stop(mano_menu_backdrop_t *backdrop) {
    if (backdrop == NULL) {
        return;
    }

    slot_destroy(backdrop, &backdrop->next);
    slot_destroy(backdrop, &backdrop->current);
    mano_text_list_clear(&backdrop->queue);
    mano_text_list_destroy(&backdrop->failed);
    set_directory(&backdrop->directory, NULL, 0U);
    backdrop->started = false;

    if (backdrop->router != NULL && mano_screen_router_current_screen(
                                        backdrop->router) != MANO_SCREEN_MENU) {
        mano_screen_router_set_cover(backdrop->router, 0.0F);
    }
}

void mano_menu_backdrop_draw(mano_menu_backdrop_t *backdrop) {
    if (backdrop == NULL || backdrop->router == NULL ||
        mano_screen_router_current_screen(backdrop->router) !=
            MANO_SCREEN_MENU) {
        return;
    }

    if (backdrop->current.handle != NULL && backdrop->hooks != NULL &&
        backdrop->hooks->menu_background_draw != NULL) {
        backdrop->hooks->menu_background_draw(backdrop->hooks->user,
                                              backdrop->current.handle);
    }
}

void mano_menu_backdrop_sync_library(mano_menu_backdrop_t *backdrop) {
    if (backdrop != NULL) {
        sync_library(backdrop);
    }
}

void mano_menu_backdrop_update_cleanup(mano_menu_backdrop_t *backdrop) {
    bool finalizing;

    if (backdrop == NULL || !backdrop->cleanup_pending) {
        return;
    }

    finalizing = backdrop->hooks != NULL &&
                 backdrop->hooks->recorder_active != NULL &&
                 backdrop->hooks->recorder_active(backdrop->hooks->user);

    if (finalizing) {
        return;
    }

    backdrop->cleanup_pending = false;
    queue_short_sweep(backdrop);

    if (backdrop->hooks != NULL && backdrop->hooks->library_refresh != NULL) {
        backdrop->hooks->library_refresh(backdrop->hooks->user);
    }
}

void mano_menu_backdrop_shutdown(mano_menu_backdrop_t *backdrop) {
    if (backdrop == NULL) {
        return;
    }

    slot_destroy(backdrop, &backdrop->next);
    slot_destroy(backdrop, &backdrop->current);
}

size_t mano_menu_backdrop_pick_random(mano_menu_backdrop_t *backdrop,
                                      size_t count) {
    uint64_t state;

    if (count == 0U) {
        return 0U;
    }

    if (backdrop == NULL) {
        return 0U;
    }

    state = backdrop->random_state;
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    backdrop->random_state = state;
    return (size_t)((state * 2685821657736338717ULL) % count);
}

bool mano_menu_backdrop_started(const mano_menu_backdrop_t *backdrop) {
    return backdrop != NULL && backdrop->started;
}

void mano_menu_backdrop_set_started(mano_menu_backdrop_t *backdrop,
                                    bool value) {
    if (backdrop != NULL) {
        backdrop->started = value;
    }
}

bool mano_menu_backdrop_cleanup_pending(const mano_menu_backdrop_t *backdrop) {
    return backdrop != NULL && backdrop->cleanup_pending;
}

void mano_menu_backdrop_set_cleanup_pending(mano_menu_backdrop_t *backdrop,
                                            bool value) {
    if (backdrop != NULL) {
        backdrop->cleanup_pending = value;
    }
}

const char *mano_menu_backdrop_directory(const mano_menu_backdrop_t *backdrop) {
    return backdrop == NULL ? NULL : backdrop->directory;
}

void *mano_menu_backdrop_current(const mano_menu_backdrop_t *backdrop) {
    return backdrop == NULL ? NULL : backdrop->current.handle;
}

void *mano_menu_backdrop_next(const mano_menu_backdrop_t *backdrop) {
    return backdrop == NULL ? NULL : backdrop->next.handle;
}

mano_text_list_t *mano_menu_backdrop_queue(mano_menu_backdrop_t *backdrop) {
    return backdrop == NULL ? NULL : &backdrop->queue;
}

mano_text_list_t *mano_menu_backdrop_failed(mano_menu_backdrop_t *backdrop) {
    return backdrop == NULL ? NULL : &backdrop->failed;
}
