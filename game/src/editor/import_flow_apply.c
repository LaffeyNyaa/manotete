#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_flow.h"
#include "manotete/game/editor/import_flow_state.h"

#include "locales_embedded.h"

static char *mano_import_relative(const char *category, const char *id,
                                  const char *target) {
    const mano_text_result_t result = mano_editor_relative_path(
        category, strlen(category), id, id != NULL ? strlen(id) : 0U, target,
        strlen(target));

    return result.status == MANO_OK ? result.text : NULL;
}

static void mano_import_apply_result(const mano_import_flow_t *flow,
                                     const mano_import_job_t *job,
                                     const mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;

    if (out->preset_voice && out->character_data != NULL) {
        char *relative = NULL;

        (void)mano_import_join_literal(&relative, "characters",
                                       out->character_data->id);

        char *presets = NULL;
        (void)mano_import_join_literal(&presets, relative, "presets");
        char *voice_path = NULL;

        (void)mano_import_join_literal(&voice_path, presets,
                                       mano_import_file_name(job->target));

        if (voice_path != NULL &&
            job->slot_index < out->character_data->presets.count) {
            (void)mano_text_assign(
                &out->character_data->presets.items[job->slot_index].voice,
                voice_path, strlen(voice_path));

            (void)mano_text_list_push(
                &mano_game_character_editor(owner)->presets_created_voices,
                voice_path, strlen(voice_path));
        }

        free(voice_path);
        free(presets);
        free(relative);
    } else if (out->music && out->map_data != NULL) {
        const char *target = job->target != NULL ? job->target : "";
        const char *stem = mano_import_file_name(target);

        const mano_text_result_t stem_text =
            mano_file_stem(target, strlen(target));

        const char *track_id =
            stem_text.status == MANO_OK ? stem_text.text : stem;

        char *rel = NULL;

        (void)mano_import_join_literal(&rel, "maps", out->map_data->id);
        char *folder = NULL;
        (void)mano_import_join_literal(&folder, rel, "music");
        char *track_rel = NULL;

        if (folder != NULL) {
            const size_t size =
                strlen(folder) + 1U + strlen(track_id) + strlen(".ogg");

            track_rel = malloc(size + 1U);

            if (track_rel != NULL) {
                snprintf(track_rel, size + 1U, "%s/%s.ogg", folder, track_id);
            }
        }

        mano_music_track_t track = {0};
        (void)mano_text_assign(&track.id, track_id, strlen(track_id));

        (void)mano_text_assign(&track.name, job->label,
                               job->label != NULL ? strlen(job->label) : 0U);

        (void)mano_text_assign(&track.rel, track_rel,
                               track_rel != NULL ? strlen(track_rel) : 0U);

        track.gain = job->gain;
        track.global = false;
        (void)mano_map_music_add(out->map_data, &track);
        free(track.id);
        free(track.name);
        free(track.rel);

        free(track_rel);
        free(folder);
        free(rel);
        free(stem_text.text);
    } else if (out->save_script && out->script_data != NULL) {
        const char *script_id = out->script_data->id;
        const size_t scene_index = job->owner_index;
        const size_t line_index = job->slot_index;
        const char *folder = "scripts/";
        const char *voices = "/voices/";

        const size_t voice_size = strlen(folder) +
                                  (script_id != NULL ? strlen(script_id) : 0U) +
                                  strlen(voices);

        const mano_text_result_t voice_name =
            mano_script_voice_name(scene_index, line_index);

        char *voice = NULL;

        if (voice_name.status == MANO_OK) {
            const size_t voice_name_size = strlen(voice_name.text);
            voice = malloc(voice_size + voice_name_size + 1U);

            if (voice != NULL) {
                size_t cursor = 0U;
                memcpy(voice + cursor, folder, strlen(folder));
                cursor += strlen(folder);

                if (script_id != NULL) {
                    memcpy(voice + cursor, script_id, strlen(script_id));
                    cursor += strlen(script_id);
                }

                memcpy(voice + cursor, voices, strlen(voices));
                cursor += strlen(voices);
                memcpy(voice + cursor, voice_name.text, voice_name_size + 1U);
            }
        }

        free(voice_name.text);

        if (voice != NULL && scene_index < out->script_data->scenes.count &&
            line_index <
                out->script_data->scenes.items[scene_index].lines.count) {
            mano_script_line_t *line =
                &out->script_data->scenes.items[scene_index]
                     .lines.items[line_index];

            (void)mano_text_assign(&line->voice, voice, strlen(voice));
            line->voice_ready = true;
            (void)mano_text_assign(&line->spoken_text, NULL, 0U);
        }

        free(voice);
    } else if (out->relative != NULL) {
        char *relative =
            mano_import_relative(out->category, out->id, job->target);

        (void)mano_text_assign(out->relative, relative,
                               relative != NULL ? strlen(relative) : 0U);

        free(relative);
    } else {
        char *relative =
            mano_import_relative(out->category, out->id, job->target);

        mano_game_set_text_field(
            mano_game_character_editor(owner)->expression_sprite,
            MANO_PATH_CAPACITY, relative,
            relative != NULL ? strlen(relative) : 0U);

        free(relative);
    }
}

static void mano_import_save_owner(const mano_import_flow_t *flow,
                                   const mano_import_job_t *job,
                                   const mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;
    mano_store_t *store = mano_game_data(owner);

    if (out->save_script && out->script_data != NULL) {
        const size_t index =
            (size_t)(out->script_data - mano_store_scripts(store)->items);

        (void)mano_store_script_save(store, index);
    }

    if (out->save_character && out->character_data != NULL) {
        (void)mano_store_character_save(store, out->character_data);
    }

    if (out->save_map && out->map_data != NULL) {
        (void)mano_store_map_save(store, out->map_data);
    }

    if (out->forget) {
        mano_asset_cache_invalidate(mano_game_assets(owner), job->target,
                                    job->target != NULL ? strlen(job->target)
                                                        : 0U);
    }
}

static bool mano_import_resolve_owner(const mano_import_flow_t *flow,
                                      const mano_import_job_t *job,
                                      mano_import_owner_t *out) {
    const mano_import_kind_entry_t *entry = mano_import_entry_for(job->kind);
    return entry != NULL && entry->resolve_owner(flow, job, out);
}

static void mano_import_apply(const mano_import_flow_t *flow,
                              const mano_import_job_t *job) {
    mano_import_owner_t out = {NULL,  NULL,  NULL,  NULL,  NULL,  NULL,
                               false, false, false, false, false, false};

    if (!mano_import_resolve_owner(flow, job, &out)) {
        return;
    }

    if (!job->ok) {
        mano_import_show_error(flow->owner, job->failure);
        return;
    }

    mano_import_apply_result(flow, job, &out);
    mano_import_save_owner(flow, job, &out);
}

static bool mano_import_resolve_target(const mano_import_flow_t *flow,
                                       const mano_import_job_t *job,
                                       mano_dialog_kind_t kind,
                                       const char *path, size_t path_size,
                                       const mano_import_target_spec_t *spec) {
    const mano_import_kind_entry_t *entry = mano_import_entry_for(kind);

    return entry != NULL &&
           entry->resolve_target(flow, job, path, path_size, spec);
}

static void mano_import_worker(void *context) {
    mano_import_job_run((mano_import_job_t *)context);
}

mano_import_flow_t *mano_import_flow_create(mano_game_t *owner) {
    if (owner == NULL) {
        return NULL;
    }

    mano_import_flow_t *flow = malloc(sizeof(*flow));

    if (flow == NULL) {
        return NULL;
    }

    flow->owner = owner;

    return flow;
}

void mano_import_flow_destroy(mano_import_flow_t *flow) { free(flow); }

void mano_import_flow_start(mano_import_flow_t *flow, mano_dialog_kind_t kind,
                            const char *path, size_t path_size) {
    if (flow == NULL || path == NULL || path_size == 0U ||
        mano_game_import_job(flow->owner) != NULL) {
        return;
    }

    mano_import_job_t *job = malloc(sizeof(*job));

    if (job == NULL) {
        return;
    }

    mano_import_job_init(job);
    job->kind = kind;
    (void)mano_text_assign(&job->source, path, path_size);

    mano_import_target_spec_t spec = {NULL, NULL, NULL, NULL};

    if (!mano_import_resolve_target(flow, job, kind, path, path_size, &spec)) {
        mano_import_spec_destroy(&spec);
        mano_import_job_destroy(job);
        free(job);
        return;
    }

    const char *extension =
        kind == MANO_DIALOG_KIND_CHARACTER_PRESET_VOICE ? "ogg" : "webp";

    const mano_file_name_parts_t parts = {
        .prefix = spec.prefix,
        .prefix_size = spec.prefix != NULL ? strlen(spec.prefix) : 0U,
        .extension = extension,
        .extension_size = strlen(extension),
    };

    char *owned_target = NULL;

    const char *target =
        mano_import_target(spec.directory, spec.name, &parts, &owned_target);

    mano_import_spec_destroy(&spec);

    if (target == NULL) {
        mano_import_job_destroy(job);
        free(job);

        mano_import_show_error(flow->owner,
                               mano_i18n_embedded_key_errSaveFailed);

        return;
    }

    (void)mano_text_assign(&job->target, target, strlen(target));
    free(owned_target);

    *mano_game_import_phase(flow->owner) = 0.0F;

    const mano_task_pool_job_t work = {mano_import_worker, job};
    const mano_task_pool_job_t discard = {NULL, NULL};

    if (mano_task_pool_submit(mano_game_tasks(flow->owner), work, discard) !=
        MANO_OK) {
        mano_import_job_destroy(job);
        free(job);

        mano_import_show_error(flow->owner,
                               mano_i18n_embedded_key_errImportFailed);

        return;
    }

    *mano_game_import_job_slot(flow->owner) = job;
}

void mano_import_flow_poll(mano_import_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    mano_game_t *owner = flow->owner;
    void **slot = mano_game_import_job_slot(owner);
    mano_import_job_t *job = *slot;

    if (job == NULL || !atomic_load(&job->finished)) {
        return;
    }

    (void)mano_task_pool_poll(mano_game_tasks(owner));
    *slot = NULL;
    mano_import_apply(flow, job);
    mano_import_job_destroy(job);
    free(job);
}
