#include <stdlib.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/script_host.h"

void mano_server_script_playback_destroy(mano_server_script_playback_t *play) {
    if (play == NULL) {
        return;
    }

    free(play->name);
    play->name = NULL;
    mano_net_str_list_destroy(play->speaker_names, play->speaker_count);
    play->speaker_names = NULL;
    play->speaker_count = 0U;

    for (size_t index = 0U; index < play->lines.count; ++index) {
        mano_server_script_line_t *line = &play->lines.items[index];
        free(line->background);
        free(line->name);
        free(line->text);
        free(line->speech);
        free(line->voice);

        for (size_t actor = 0U; actor < line->actors.count; ++actor) {
            free(line->actors.items[actor].sprite);
        }

        MANO_NET_LIST_DESTROY(&line->actors);
    }

    MANO_NET_LIST_DESTROY(&play->lines);
}

void mano_server_script_destroy(mano_server_script_t *script) {
    if (script == NULL) {
        return;
    }

    free(script->name);
    free(script->snapshot_rel);
    free(script->script_id);
    free(script->rel_prefix);
    free(script->missing_peers);
    script->name = NULL;
    script->snapshot_rel = NULL;
    script->script_id = NULL;
    script->rel_prefix = NULL;
    script->missing_peers = NULL;
    script->missing_count = 0U;
    script->missing_capacity = 0U;
}

void mano_script_publish_file_list_destroy(
    mano_script_publish_file_list_t *files) {
    if (files == NULL) {
        return;
    }

    for (size_t index = 0U; index < files->count; ++index) {
        free(files->items[index].rel);
        free(files->items[index].path);
    }

    MANO_NET_LIST_DESTROY(files);
}

void mano_script_snapshot_result_destroy(
    mano_script_snapshot_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->name);
    free(result->script_id);
    result->name = NULL;
    result->script_id = NULL;
    mano_script_publish_file_list_destroy(&result->files);
}

void mano_script_snapshot_job_destroy(mano_script_snapshot_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->name);
    free(job->archive_path);
    free(job->root);
    job->name = NULL;
    job->archive_path = NULL;
    job->root = NULL;
}
