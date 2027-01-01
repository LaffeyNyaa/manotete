#include "manotete/game/editor/import_flow.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_flow_state.h"
#include "manotete/game/ui/state_script.h"

#include "locales_embedded.h"

void mano_import_spec_destroy(mano_import_target_spec_t *spec) {
    free(spec->directory);
    free(spec->generated_name);
    spec->directory = NULL;
    spec->generated_name = NULL;
    spec->name = NULL;
    spec->prefix = NULL;
}

void mano_import_show_error(const mano_game_t *owner, const char *reason) {
    const mano_locale_t *locale = mano_locale_instance();
    const char *title_key = mano_i18n_embedded_key_errImportFailed;

    const char *title =
        locale != NULL ? mano_locale_tr(locale, title_key, strlen(title_key))
                       : NULL;

    const char *message_key =
        reason != NULL && reason[0] != '\0' ? reason : title_key;

    const char *message = locale != NULL ? mano_locale_tr(locale, message_key,
                                                          strlen(message_key))
                                         : NULL;

    if (title == NULL) {
        title = "";
    }

    if (message == NULL) {
        message = "";
    }

    mano_game_show_error(owner, title, strlen(title), message, strlen(message));
}

const char *mano_import_file_name(const char *path) {
    const char *base = path != NULL ? path : "";

    for (const char *cursor = base; *cursor != '\0'; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') {
            base = cursor + 1;
        }
    }

    return base;
}

const char *mano_import_join_literal(char **out, const char *left,
                                     const char *right) {
    const size_t left_size = strlen(left);
    const size_t right_size = strlen(right);
    char *joined = malloc(left_size + 1U + right_size + 1U);

    if (joined == NULL) {
        return NULL;
    }

    memcpy(joined, left, left_size);
    joined[left_size] = '/';
    memcpy(joined + left_size + 1U, right, right_size + 1U);
    *out = joined;

    return joined;
}

const char *mano_import_target(const char *directory, const char *name,
                               const mano_file_name_parts_t *parts,
                               char **owned) {
    *owned = NULL;

    if (name != NULL && name[0] != '\0') {
        const mano_text_result_t joined =
            mano_file_join(directory, strlen(directory), name, strlen(name));

        if (joined.status == MANO_OK) {
            *owned = joined.text;
        }

        return *owned;
    }

    const mano_text_result_t unique =
        mano_editor_unique_file(directory, strlen(directory), parts);

    if (unique.status == MANO_OK) {
        *owned = unique.text;
    }

    return *owned;
}

static bool mano_import_target_sprite(mano_import_flow_t *flow,
                                      mano_import_job_t *job, const char *path,
                                      size_t path_size,
                                      mano_import_target_spec_t *spec) {
    (void)path;
    (void)path_size;

    mano_game_t *owner = flow->owner;
    mano_character_editor_state_t *editor = mano_game_character_editor(owner);
    mano_character_t *character = mano_game_current_character(owner);

    if (character == NULL || !editor->expression_modal_open) {
        return false;
    }

    editor->message[0] = '\0';

    const mano_text_result_t dir =
        mano_store_character_dir(mano_game_data(owner), character);

    if (dir.status != MANO_OK || dir.text == NULL) {
        return false;
    }

    spec->directory = dir.text;
    job->owner_index = editor->character_index;
    spec->prefix = "sprite";

    return true;
}

static bool mano_import_owner_sprite(mano_import_flow_t *flow,
                                     mano_import_job_t *job,
                                     mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;

    const mano_character_editor_state_t *editor =
        mano_game_character_editor(owner);

    if (job->owner_index != editor->character_index ||
        !editor->expression_modal_open) {
        return false;
    }

    out->character_data = mano_game_current_character(owner);

    if (out->character_data == NULL) {
        return false;
    }

    out->relative = NULL;
    out->category = "characters";
    out->id = out->character_data->id;

    return true;
}

static bool mano_import_target_voice(mano_import_flow_t *flow,
                                     mano_import_job_t *job, const char *path,
                                     size_t path_size,
                                     mano_import_target_spec_t *spec) {
    (void)path;
    (void)path_size;

    mano_game_t *owner = flow->owner;
    mano_character_editor_state_t *editor = mano_game_character_editor(owner);
    mano_character_t *character = mano_game_current_character(owner);

    if (character == NULL) {
        return false;
    }

    editor->message[0] = '\0';

    const mano_text_result_t dir =
        mano_store_character_dir(mano_game_data(owner), character);

    if (dir.status != MANO_OK || dir.text == NULL) {
        return false;
    }

    spec->directory = dir.text;
    job->owner_index = editor->character_index;
    spec->name = "voice.ogg";

    return true;
}

static bool mano_import_owner_voice(mano_import_flow_t *flow,
                                    mano_import_job_t *job,
                                    mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;

    const mano_character_editor_state_t *editor =
        mano_game_character_editor(owner);

    if (job->owner_index != editor->character_index) {
        return false;
    }

    out->character_data = mano_game_current_character(owner);

    if (out->character_data == NULL) {
        return false;
    }

    out->relative = &out->character_data->voice;
    out->category = "characters";
    out->id = out->character_data->id;
    out->save_character = true;

    return true;
}

static bool mano_import_target_preset_voice(mano_import_flow_t *flow,
                                            mano_import_job_t *job,
                                            const char *path, size_t path_size,
                                            mano_import_target_spec_t *spec) {
    (void)path;
    (void)path_size;

    mano_game_t *owner = flow->owner;
    mano_character_editor_state_t *editor = mano_game_character_editor(owner);
    mano_character_t *character = mano_game_current_character(owner);
    size_t preset_index = 0U;

    if (character == NULL || !editor->presets_modal_open ||
        !mano_editor_preset_index_by_name(
            character, editor->preset_voice_target,
            strlen(editor->preset_voice_target), &preset_index)) {
        return false;
    }

    editor->presets_message[0] = '\0';

    const mano_text_result_t dir =
        mano_file_join("", 0U, "presets", strlen("presets"));

    const mano_text_result_t character_dir =
        mano_store_character_dir(mano_game_data(owner), character);

    const mano_text_result_t joined =
        character_dir.status == MANO_OK && character_dir.text != NULL &&
                dir.status == MANO_OK
            ? mano_file_join(character_dir.text, strlen(character_dir.text),
                             "presets", strlen("presets"))
            : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    free(character_dir.text);
    free(dir.text);

    if (joined.status != MANO_OK) {
        return false;
    }

    (void)mano_file_io_make_dir(joined.text, strlen(joined.text));
    spec->directory = joined.text;
    job->owner_index = editor->character_index;

    (void)mano_text_assign(&job->preset_name, editor->preset_voice_target,
                           strlen(editor->preset_voice_target));

    spec->prefix = "preset";

    return true;
}

static bool mano_import_owner_preset_voice(mano_import_flow_t *flow,
                                           mano_import_job_t *job,
                                           mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;

    const mano_character_editor_state_t *editor =
        mano_game_character_editor(owner);

    out->character_data = mano_game_current_character(owner);
    size_t target = 0U;

    const bool found =
        out->character_data != NULL &&
        mano_editor_preset_index_by_name(
            out->character_data, job->preset_name,
            job->preset_name != NULL ? strlen(job->preset_name) : 0U, &target);

    if (job->owner_index != editor->character_index ||
        !editor->presets_modal_open || !found) {
        (void)mano_file_io_remove_quiet(
            job->target, job->target != NULL ? strlen(job->target) : 0U);

        return false;
    }

    job->slot_index = target;
    out->preset_voice = true;

    return true;
}

static bool mano_import_target_script_voice(mano_import_flow_t *flow,
                                            mano_import_job_t *job,
                                            const char *path, size_t path_size,
                                            mano_import_target_spec_t *spec) {
    (void)path;
    (void)path_size;

    mano_game_t *owner = flow->owner;
    const mano_script_state_t *view = mano_game_script_view(owner);
    size_t scene_index = 0U;
    size_t line_index = 0U;
    const size_t script_index = mano_game_script_editor(owner)->script_index;

    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(owner));

    if (view == NULL || script_index >= scripts->count ||
        !mano_script_state_selection(view, &scene_index, &line_index)) {
        return false;
    }

    const mano_script_document_t *script = &scripts->items[script_index];

    if (scene_index >= script->scenes.count ||
        line_index >= script->scenes.items[scene_index].lines.count) {
        return false;
    }

    const mano_text_result_t script_dir =
        mano_store_script_dir(mano_game_data(owner), script);

    if (script_dir.status != MANO_OK || script_dir.text == NULL) {
        return false;
    }

    const mano_text_result_t dir = mano_file_join(
        script_dir.text, strlen(script_dir.text), "voices", strlen("voices"));

    free(script_dir.text);

    if (dir.status != MANO_OK || dir.text == NULL) {
        return false;
    }

    (void)mano_file_io_make_dir(dir.text, strlen(dir.text));
    spec->directory = dir.text;
    spec->generated_name = mano_script_voice_name(scene_index, line_index).text;
    spec->name = spec->generated_name;
    job->script_index = script_index;
    job->owner_index = scene_index;
    job->slot_index = line_index;

    return spec->generated_name != NULL;
}

static bool mano_import_owner_script_voice(mano_import_flow_t *flow,
                                           mano_import_job_t *job,
                                           mano_import_owner_t *out) {
    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(flow->owner));

    if (job->script_index >= scripts->count) {
        return false;
    }

    out->script_data = &scripts->items[job->script_index];

    if (job->owner_index >= out->script_data->scenes.count ||
        job->slot_index >=
            out->script_data->scenes.items[job->owner_index].lines.count) {
        return false;
    }

    out->save_script = true;

    return true;
}

static bool mano_import_target_thumbnail(mano_import_flow_t *flow,
                                         mano_import_job_t *job,
                                         const char *path, size_t path_size,
                                         mano_import_target_spec_t *spec) {
    (void)path;
    (void)path_size;

    mano_game_t *owner = flow->owner;
    mano_map_editor_state_t *editor = mano_game_map_editor(owner);
    mano_map_t *map_data = mano_game_current_map(owner);

    if (map_data == NULL) {
        return false;
    }

    editor->message[0] = '\0';

    const mano_text_result_t dir =
        mano_store_map_dir(mano_game_data(owner), map_data);

    if (dir.status != MANO_OK || dir.text == NULL) {
        return false;
    }

    spec->directory = dir.text;
    job->owner_index = editor->map_index;
    spec->name = "thumbnail.webp";

    return true;
}

static bool mano_import_owner_thumbnail(mano_import_flow_t *flow,
                                        mano_import_job_t *job,
                                        mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;
    const mano_map_editor_state_t *editor = mano_game_map_editor(owner);
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(owner));

    if (job->owner_index != editor->map_index ||
        job->owner_index >= maps->count) {
        return false;
    }

    out->map_data = mano_game_current_map(owner);

    if (out->map_data == NULL) {
        return false;
    }

    out->relative = &maps->items[job->owner_index].thumbnail;
    out->category = "maps";
    out->id = maps->items[job->owner_index].id;
    out->save_map = true;
    out->forget = true;

    return true;
}

static bool mano_import_target_scene_image(mano_import_flow_t *flow,
                                           mano_import_job_t *job,
                                           const char *path, size_t path_size,
                                           mano_import_target_spec_t *spec) {
    (void)path;
    (void)path_size;

    mano_game_t *owner = flow->owner;
    mano_map_editor_state_t *editor = mano_game_map_editor(owner);
    mano_map_t *map_data = mano_game_current_map(owner);

    if (map_data == NULL || mano_game_current_scene(owner) == NULL) {
        return false;
    }

    editor->message[0] = '\0';

    const mano_text_result_t dir =
        mano_store_map_dir(mano_game_data(owner), map_data);

    if (dir.status != MANO_OK || dir.text == NULL) {
        return false;
    }

    spec->directory = dir.text;
    job->owner_index = editor->map_index;
    job->slot_index = editor->scene_index;
    spec->prefix = "scene";

    return true;
}

static bool mano_import_owner_scene_image(mano_import_flow_t *flow,
                                          mano_import_job_t *job,
                                          mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;
    const mano_map_editor_state_t *editor = mano_game_map_editor(owner);

    if (job->owner_index != editor->map_index ||
        job->slot_index != editor->scene_index) {
        return false;
    }

    out->map_data = mano_game_current_map(owner);

    if (out->map_data == NULL ||
        job->slot_index >= out->map_data->scenes.count) {
        return false;
    }

    out->relative = &out->map_data->scenes.items[job->slot_index].image;
    out->category = "maps";
    out->id = out->map_data->id;
    out->save_map = true;

    return true;
}

static bool mano_import_target_music(mano_import_flow_t *flow,
                                     mano_import_job_t *job, const char *path,
                                     size_t path_size,
                                     mano_import_target_spec_t *spec) {
    mano_game_t *owner = flow->owner;
    mano_map_editor_state_t *editor = mano_game_map_editor(owner);
    mano_map_t *map_data = mano_game_current_map(owner);

    if (map_data == NULL) {
        return false;
    }

    editor->message[0] = '\0';

    const mano_text_result_t map_dir =
        mano_store_map_dir(mano_game_data(owner), map_data);

    const mano_text_result_t dir =
        map_dir.status == MANO_OK && map_dir.text != NULL
            ? mano_file_join(map_dir.text, strlen(map_dir.text), "music",
                             strlen("music"))
            : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    free(map_dir.text);

    if (dir.status != MANO_OK || dir.text == NULL) {
        return false;
    }

    (void)mano_file_io_make_dir(dir.text, strlen(dir.text));
    const mano_text_result_t id = mano_editor_random_music_id();

    if (id.status != MANO_OK) {
        free(dir.text);
        return false;
    }

    const size_t id_size = strlen(id.text);
    const size_t name_size = id_size + strlen(".ogg");
    char *name = malloc(name_size + 1U);

    if (name == NULL) {
        free(id.text);
        free(dir.text);
        return false;
    }

    memcpy(name, id.text, id_size);
    memcpy(name + id_size, ".ogg", strlen(".ogg") + 1U);
    free(id.text);

    spec->directory = dir.text;
    spec->generated_name = name;
    spec->name = spec->generated_name;
    job->owner_index = editor->map_index;
    (void)mano_text_assign(&job->label, path, path_size);

    return true;
}

static bool mano_import_owner_music(mano_import_flow_t *flow,
                                    mano_import_job_t *job,
                                    mano_import_owner_t *out) {
    mano_game_t *owner = flow->owner;
    const mano_map_editor_state_t *editor = mano_game_map_editor(owner);

    if (job->owner_index != editor->map_index) {
        return false;
    }

    out->map_data = mano_game_current_map(owner);

    if (out->map_data == NULL) {
        return false;
    }

    out->music = true;
    out->save_map = true;

    return true;
}

const mano_import_kind_entry_t *mano_import_entry_for(mano_dialog_kind_t kind) {
    static const mano_import_kind_entry_t entries[7] = {
        {MANO_DIALOG_KIND_CHARACTER_SPRITE, mano_import_target_sprite,
         mano_import_owner_sprite},
        {MANO_DIALOG_KIND_CHARACTER_VOICE, mano_import_target_voice,
         mano_import_owner_voice},
        {MANO_DIALOG_KIND_CHARACTER_PRESET_VOICE,
         mano_import_target_preset_voice, mano_import_owner_preset_voice},
        {MANO_DIALOG_KIND_SCRIPT_VOICE, mano_import_target_script_voice,
         mano_import_owner_script_voice},
        {MANO_DIALOG_KIND_MAP_THUMBNAIL, mano_import_target_thumbnail,
         mano_import_owner_thumbnail},
        {MANO_DIALOG_KIND_SCENE_IMAGE, mano_import_target_scene_image,
         mano_import_owner_scene_image},
        {MANO_DIALOG_KIND_MAP_MUSIC, mano_import_target_music,
         mano_import_owner_music},
    };

    for (size_t index = 0; index < sizeof(entries) / sizeof(entries[0]);
         ++index) {
        if (entries[index].kind == kind) {
            return &entries[index];
        }
    }

    return NULL;
}
