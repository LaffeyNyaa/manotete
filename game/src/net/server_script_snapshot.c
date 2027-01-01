#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/snapshot_archive_loader.h"
#include "manotete/game/net/snapshot_archive_loader_types.h"

static void mano_publish_file_destroy(mano_script_publish_file_t *file) {
    free(file->rel);
    free(file->path);
}

static void mano_join_path(char *out, size_t capacity, const char *root,
                           const char *rel) {
    const size_t root_size = strlen(root);
    const size_t rel_size = strlen(rel);

    if (root_size + 1U + rel_size >= capacity) {
        out[0] = '\0';
        return;
    }

    memcpy(out, root, root_size);
    out[root_size] = '/';
    memcpy(out + root_size + 1U, rel, rel_size + 1U);
}

mano_script_snapshot_result_t
mano_run_snapshot_job(const mano_script_snapshot_job_t *job) {
    mano_script_snapshot_result_t result;
    memset(&result, 0, sizeof(result));

    if (job == NULL) {
        return result;
    }

    result.name = job->name != NULL
                      ? mano_net_str_dup(job->name, strlen(job->name))
                      : NULL;

    result.generation = job->generation;
    result.uploader = job->uploader;
    result.reason = (mano_script_error_t)MANO_SCRIPT_ERROR_SNAPSHOTINVALID;

    if (job->archive_path == NULL || job->root == NULL) {
        return result;
    }

    (void)mano_file_io_remove_tree_quiet(job->root, strlen(job->root));

    if (mano_file_io_make_dir(job->root, strlen(job->root)) != MANO_OK) {
        result.reason = (mano_script_error_t)MANO_SCRIPT_ERROR_STORAGEFAILED;
        return result;
    }

    mano_snapshot_archive_scan_t scan;
    memset(&scan, 0, sizeof(scan));

    uint8_t reason = mano_snapshot_scan_archive(
        job->archive_path, strlen(job->archive_path), &scan);

    if (reason == MANO_OK) {
        reason = mano_snapshot_extract(&scan, job->root, strlen(job->root),
                                       &result.lines, &result.scenes);
    }

    if (reason == MANO_OK && scan.script_id != NULL) {
        result.script_id =
            mano_net_str_dup(scan.script_id, strlen(scan.script_id));
    }

    if (reason == MANO_OK) {
        result.reason = (mano_script_error_t)MANO_SCRIPT_ERROR_NONE;

        for (size_t index = 0U; index < scan.data_files.count; ++index) {
            const mano_snapshot_member_t *member =
                &scan.data_files.items[index];

            mano_script_publish_file_t file;
            memset(&file, 0, sizeof(file));

            file.rel = mano_net_str_dup(
                member->rel, member->rel != NULL ? strlen(member->rel) : 0U);

            char path[1024];

            mano_join_path(path, sizeof(path), job->root,
                           member->rel != NULL ? member->rel : "");

            file.path = mano_net_str_dup(path, strlen(path));
            file.size = (uint32_t)member->bytes_size;

            const mano_sha256_digest_t digest =
                mano_sha256_hash(member->bytes, member->bytes_size);

            memcpy(file.digest, digest.bytes, sizeof(file.digest));
            file.ok = true;
            MANO_NET_LIST_PUSH(&result.files, file);
        }
    } else {
        result.reason = (mano_script_error_t)reason;
        (void)mano_file_io_remove_tree_quiet(job->root, strlen(job->root));
    }

    mano_snapshot_archive_scan_destroy(&scan);
    (void)mano_publish_file_destroy;
    return result;
}
