#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/text.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_conversion.h"

#include "locales_embedded.h"

mano_text_result_t mano_editor_random_music_id(void) {
    return mano_file_random_token(16U);
}

void mano_import_job_init(mano_import_job_t *job) {
    if (job == NULL) {
        return;
    }

    job->kind = MANO_DIALOG_KIND_NONE;
    job->source = NULL;
    job->target = NULL;
    job->owner_index = 0U;
    job->script_index = 0U;
    job->slot_index = 0U;
    job->preset_name = NULL;
    job->label = NULL;
    job->gain = 1.0F;
    job->ok = false;
    job->failure = NULL;
    atomic_init(&job->finished, false);
}

void mano_import_job_destroy(mano_import_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->source);
    free(job->target);
    free(job->preset_name);
    free(job->label);
    free(job->failure);
    job->source = NULL;
    job->target = NULL;
    job->preset_name = NULL;
    job->label = NULL;
    job->failure = NULL;
    job->ok = false;
}

void mano_import_job_run(mano_import_job_t *job) {
    if (job == NULL) {
        return;
    }

    mano_import_conversion_run(job);

    if (!job->ok && job->failure == NULL) {
        const char *key = mano_i18n_embedded_key_errImportFailed;

        const char *text =
            mano_locale_tr(mano_locale_instance(), key, strlen(key));

        if (text != NULL) {
            (void)mano_text_assign(&job->failure, text, strlen(text));
        }
    }

    atomic_store(&job->finished, true);
}
