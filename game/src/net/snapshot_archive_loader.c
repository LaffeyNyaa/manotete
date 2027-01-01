#include "manotete/game/net/snapshot_archive_loader.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol_script_types.h"
#include "manotete/game/net/resource_store_types.h"
#include "manotete/game/net/snapshot_archive_loader_types.h"

#define MANO_SNAPSHOT_MAX_ENTRIES 4096U
#define MANO_SNAPSHOT_MAX_FILE_BYTES (64ULL * 1024ULL)
#define MANO_SNAPSHOT_MAX_TOTAL_BYTES (256ULL * 1024ULL * 1024ULL)

void mano_snapshot_archive_scan_destroy(mano_snapshot_archive_scan_t *scan) {
    if (scan == NULL) {
        return;
    }

    for (size_t index = 0U; index < scan->data_files.count; ++index) {
        free(scan->data_files.items[index].rel);
    }

    MANO_NET_LIST_DESTROY(&scan->data_files);
    mano_archive_entry_list_destroy((mano_archive_entry_list_t *)scan->entries);
    free(scan->script_id);
    memset(scan, 0, sizeof(*scan));
}

mano_status_t mano_snapshot_manifest_id(const uint8_t *bytes, size_t size,
                                        char **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (bytes == NULL || size == 0U || size > MANO_SNAPSHOT_MAX_FILE_BYTES) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse((const char *)bytes, size, &root) != MANO_OK ||
        root == NULL) {
        return MANO_ERR_INVALID;
    }

    bool found = false;

    for (const mano_json_t *field = root->child; field != NULL;
         field = field->next) {
        if (field->key != NULL && strcmp(field->key, "script_id") == 0 &&
            field->text != NULL && field->text_size > 0U &&
            field->text_size < MANO_NET_ID_CAPACITY) {
            *out = mano_net_str_dup(field->text, field->text_size);
            found = *out != NULL;
            break;
        }
    }

    mano_json_destroy(root);
    if (found) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

uint8_t mano_snapshot_take_data(const mano_archive_entry_t *entry,
                                mano_snapshot_archive_scan_t *scan) {
    if (entry == NULL || scan == NULL || entry->name == NULL) {
        return MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
    }

    const size_t name_size =
        entry->name_size != 0U ? entry->name_size : strlen(entry->name);

    if (name_size <= 5U || memcmp(entry->name, "data/", 5U) != 0) {
        return MANO_SCRIPT_ERROR_NONE;
    }

    const char *rel = entry->name + 5U;
    const size_t rel_size = name_size - 5U;

    if (!mano_is_safe_rel(rel, rel_size) || entry->data_size > UINT32_MAX) {
        return MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
    }

    if (scan->total_bytes + entry->data_size > MANO_SNAPSHOT_MAX_TOTAL_BYTES ||
        scan->data_files.count >= MANO_SNAPSHOT_MAX_ENTRIES) {
        return MANO_SCRIPT_ERROR_SNAPSHOTTOOLARGE;
    }

    for (size_t index = 0U; index < scan->data_files.count; ++index) {
        if (mano_net_text_equal(scan->data_files.items[index].rel,
                                strlen(scan->data_files.items[index].rel), rel,
                                rel_size)) {
            return MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
        }
    }

    mano_snapshot_member_t member;
    memset(&member, 0, sizeof(member));
    member.rel = mano_net_str_dup(rel, rel_size);
    member.bytes = entry->data;
    member.bytes_size = entry->data_size;
    MANO_NET_LIST_PUSH(&scan->data_files, member);
    scan->total_bytes += entry->data_size;
    return MANO_SCRIPT_ERROR_NONE;
}

uint8_t mano_snapshot_scan_archive(const char *path, size_t path_size,
                                   mano_snapshot_archive_scan_t *scan) {
    if (scan == NULL || path == NULL || path_size == 0U) {
        return MANO_SCRIPT_ERROR_SNAPSHOTMISSING;
    }

    mano_snapshot_archive_scan_destroy(scan);

    uint64_t archive_bytes = 0ULL;

    if (mano_file_io_size(path, path_size, &archive_bytes) != MANO_OK) {
        return MANO_SCRIPT_ERROR_SNAPSHOTMISSING;
    }

    if (archive_bytes > MANO_SNAPSHOT_MAX_TOTAL_BYTES) {
        return MANO_SCRIPT_ERROR_SNAPSHOTTOOLARGE;
    }

    mano_archive_entry_list_t *entries = NULL;

    if (mano_archive_read(path, path_size, &entries) != MANO_OK ||
        entries == NULL) {
        return MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
    }

    if (mano_archive_entry_list_count(entries) > MANO_SNAPSHOT_MAX_ENTRIES) {
        mano_archive_entry_list_destroy(entries);
        return MANO_SCRIPT_ERROR_SNAPSHOTTOOLARGE;
    }

    scan->entries = entries;
    bool manifest_seen = false;

    for (size_t index = 0U; index < mano_archive_entry_list_count(entries);
         ++index) {
        const mano_archive_entry_t *entry =
            mano_archive_entry_list_at(entries, index);

        if (entry->name != NULL && strcmp(entry->name, "snapshot.json") == 0) {
            if (entry->data_size > MANO_SNAPSHOT_MAX_FILE_BYTES ||
                mano_snapshot_manifest_id(entry->data, entry->data_size,
                                          &scan->script_id) != MANO_OK) {
                return MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
            }

            manifest_seen = true;
            continue;
        }

        const uint8_t reason = mano_snapshot_take_data(entry, scan);

        if (reason != MANO_SCRIPT_ERROR_NONE) {
            return reason;
        }
    }

    return manifest_seen ? MANO_SCRIPT_ERROR_NONE
                         : MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
}

uint8_t mano_snapshot_extract(const mano_snapshot_archive_scan_t *scan,
                              const char *root, size_t root_size,
                              uint32_t *out_lines, uint32_t *out_scenes) {
    if (out_lines != NULL) {
        *out_lines = 0U;
    }

    if (out_scenes != NULL) {
        *out_scenes = 0U;
    }

    if (scan == NULL || root == NULL || root_size == 0U) {
        return MANO_SCRIPT_ERROR_STORAGEFAILED;
    }

    for (size_t index = 0U; index < scan->data_files.count; ++index) {
        const mano_snapshot_member_t *member = &scan->data_files.items[index];
        const size_t rel_size = member->rel != NULL ? strlen(member->rel) : 0U;

        if (member->rel == NULL || !mano_is_safe_rel(member->rel, rel_size)) {
            return MANO_SCRIPT_ERROR_SNAPSHOTINVALID;
        }

        const size_t root_len = mano_text_length(root, root_size);
        const size_t path_size = root_len + 1U + rel_size + 1U;
        char *path = malloc(path_size);

        if (path == NULL) {
            return MANO_SCRIPT_ERROR_STORAGEFAILED;
        }

        memcpy(path, root, root_len);
        path[root_len] = '/';
        memcpy(path + root_len + 1U, member->rel, rel_size + 1U);

        const char *slash = strrchr(path + root_len + 1U, '/');

        if (slash != NULL) {
            char *dir = mano_net_str_dup(path, (size_t)(slash - path));
            (void)mano_file_io_make_dir(dir, strlen(dir));
            free(dir);
        }

        const mano_status_t status = mano_file_io_write(
            path, path_size - 1U, member->bytes, member->bytes_size);

        free(path);

        if (status != MANO_OK) {
            return MANO_SCRIPT_ERROR_STORAGEFAILED;
        }
    }

    return MANO_SCRIPT_ERROR_NONE;
}
