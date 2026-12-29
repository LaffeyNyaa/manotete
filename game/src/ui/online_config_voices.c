#include "manotete/game/ui/online_config_voices.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/screen_host.h"

static char *copy_bytes(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

bool mano_online_voice_jobs_submit(
    mano_online_voice_job_list_t *jobs,
    const mano_online_voice_job_target_t *target) {
    if (jobs->count == jobs->capacity) {
        const size_t capacity = jobs->capacity == 0U ? 4U : jobs->capacity * 2U;

        mano_online_voice_job_t *grown =
            realloc(jobs->items, capacity * sizeof(*grown));

        if (grown == NULL) {
            return false;
        }

        jobs->items = grown;
        jobs->capacity = capacity;
    }

    char *api_key = copy_bytes(target->api_key, target->api_key_size);
    char *voice_id = copy_bytes(target->voice_id, target->voice_id_size);

    if (api_key == NULL || voice_id == NULL) {
        free(api_key);
        free(voice_id);
        return false;
    }

    jobs->items[jobs->count++] = (mano_online_voice_job_t){
        .api_key = api_key,
        .voice_id = voice_id,
        .delete_operation = target->delete_operation,
        .delete_all_operation = target->delete_all_operation,
        .wanted = true,
    };

    (void)target->screen;
    (void)target->screen_size;
    (void)target->session;
    return true;
}

void mano_online_voice_jobs_cancel(mano_online_voice_job_list_t *jobs) {
    for (size_t index = 0U; index < jobs->count; ++index) {
        jobs->items[index].wanted = false;
    }
}

void mano_online_voice_report_error(mano_game_t *game, const char *key,
                                    size_t key_size) {
    const char *title =
        mano_locale_tr(mano_locale_instance(), "errVoiceOperation", 17);

    const char *message = mano_locale_tr(mano_locale_instance(), key, key_size);

    mano_screen_host_show_error(mano_game_screens_ui(game), title,
                                strlen(title), message, strlen(message));
}
