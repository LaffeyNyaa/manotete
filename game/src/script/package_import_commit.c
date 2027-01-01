#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/script/package_import_io.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/game/script/package_tree_types.h"

#include "locales_embedded.h"

void mano_package_import_io_rollback_writes(
    const mano_pending_write_list_t *writes) {
    if (writes == NULL) {
        return;
    }

    for (size_t index = writes->count; index != 0U; --index) {
        mano_pending_write_t *item = &writes->items[index - 1U];

        if (item->had_original) {
            if (mano_file_io_write_atomic(item->path, strlen(item->path),
                                          item->original,
                                          item->size) != MANO_OK) {
                // The engine already reported this restore, and the remaining
                // files still need theirs, so the rollback keeps going.
                mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                                      mano_i18n_embedded_key_logFileWriteFailed,
                                      item->path, "");
            }
        } else {
            (void)mano_file_io_remove(item->path, strlen(item->path));
        }
    }
}

bool mano_package_import_io_assemble_import(
    const char *temporary_dir, size_t temporary_dir_size,
    const mano_package_payload_list_t *payloads,
    const mano_script_document_t *imported, const char *destination,
    size_t destination_size) {
    if (temporary_dir == NULL || payloads == NULL || imported == NULL ||
        destination == NULL) {
        return false;
    }

    const char *folder = "scripts/";
    const char *document_name = "/script.json";

    const size_t document_rel_size =
        strlen(folder) + destination_size + strlen(document_name);

    char *document_rel = malloc(document_rel_size + 1U);

    if (document_rel == NULL) {
        return false;
    }

    memcpy(document_rel, folder, strlen(folder));
    memcpy(document_rel + strlen(folder), destination, destination_size);

    memcpy(document_rel + strlen(folder) + destination_size, document_name,
           strlen(document_name) + 1U);

    bool has_document = false;
    bool ok = true;

    for (size_t index = 0; index < payloads->count; ++index) {
        const mano_package_payload_t *payload = &payloads->items[index];
        const size_t path_size = strlen(payload->path);

        if (path_size == document_rel_size &&
            memcmp(payload->path, document_rel, document_rel_size) == 0) {
            has_document = true;
        }

        const mano_text_result_t target = mano_file_join(
            temporary_dir, temporary_dir_size, payload->path, path_size);

        if (target.status != MANO_OK ||
            !mano_script_package_write_bytes(target.text, strlen(target.text),
                                             payload->data, payload->size)) {
            ok = false;
        }

        free(target.text);

        if (!ok) {
            break;
        }
    }

    if (ok && !has_document) {
        mano_json_t *stored = mano_script_package_script_to_json(imported);

        const mano_text_result_t dumped =
            stored != NULL ? mano_json_dump(stored)
                           : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

        mano_json_destroy(stored);

        const mano_text_result_t target = mano_file_join(
            temporary_dir, temporary_dir_size, document_rel, document_rel_size);

        if (dumped.status != MANO_OK || target.status != MANO_OK ||
            !mano_script_package_write_bytes(target.text, strlen(target.text),
                                             (const uint8_t *)dumped.text,
                                             strlen(dumped.text))) {
            ok = false;
        }

        free(dumped.text);
        free(target.text);
    }

    free(document_rel);

    return ok;
}

bool mano_package_import_io_commit_import(
    const mano_store_t *data, const char *temporary_dir,
    size_t temporary_dir_size, const mano_package_payload_list_t *payloads,
    const char *destination, size_t destination_size) {
    if (data == NULL || temporary_dir == NULL || payloads == NULL ||
        destination == NULL) {
        return false;
    }

    mano_pending_write_list_t writes = {NULL, 0U, 0U};
    const char *folder = "scripts/";
    const char *document_name = "/script.json";

    const size_t document_rel_size =
        strlen(folder) + destination_size + strlen(document_name);

    char *document_rel = malloc(document_rel_size + 1U);

    if (document_rel == NULL) {
        return false;
    }

    memcpy(document_rel, folder, strlen(folder));
    memcpy(document_rel + strlen(folder), destination, destination_size);

    memcpy(document_rel + strlen(folder) + destination_size, document_name,
           strlen(document_name) + 1U);

    bool committed = true;

    for (size_t index = 0; index <= payloads->count && committed; ++index) {
        const char *relative = index < payloads->count
                                   ? payloads->items[index].path
                                   : document_rel;

        if (index == payloads->count) {
            bool present = false;

            for (size_t prior = 0; prior < payloads->count; ++prior) {
                if (strcmp(payloads->items[prior].path, document_rel) == 0) {
                    present = true;
                    break;
                }
            }

            if (present) {
                break;
            }
        }

        const mano_text_result_t final_path =
            mano_store_path(data, relative, strlen(relative));

        if (final_path.status != MANO_OK || final_path.text == NULL) {
            committed = false;
            break;
        }

        mano_pending_write_t write = {NULL, false, NULL, 0U};
        bool exists = false;

        if (mano_file_io_exists(final_path.text, strlen(final_path.text),
                                &exists) != MANO_OK) {
            committed = false;
        } else if (exists) {
            const mano_bytes_result_t original =
                mano_file_io_read(final_path.text, strlen(final_path.text));

            if (original.status != MANO_OK) {
                committed = false;
            } else if (mano_text_copy(final_path.text, strlen(final_path.text),
                                      &write.path) != MANO_OK) {
                free(original.data);
                committed = false;
            } else {
                write.had_original = true;
                write.original = original.data;
                write.size = original.size;
            }
        } else if (mano_text_copy(final_path.text, strlen(final_path.text),
                                  &write.path) != MANO_OK) {
            committed = false;
        }

        if (!committed) {
            mano_pending_write_destroy(&write);
            free(final_path.text);
            break;
        }

        const mano_text_result_t staged = mano_file_join(
            temporary_dir, temporary_dir_size, relative, strlen(relative));

        const mano_bytes_result_t bytes =
            staged.status == MANO_OK
                ? mano_file_io_read(staged.text, strlen(staged.text))
                : (mano_bytes_result_t){MANO_ERR_INVALID, NULL, 0U};

        free(staged.text);

        if (bytes.status != MANO_OK ||
            mano_list_reserve((void **)&writes.items, &writes.capacity,
                              writes.count + 1U,
                              sizeof(mano_pending_write_t)) != MANO_OK) {
            free(bytes.data);
            mano_pending_write_destroy(&write);
            free(final_path.text);
            committed = false;
            break;
        }

        // Recorded before the write so a partial file is rolled back too.
        writes.items[writes.count++] = write;

        if (!mano_script_package_write_bytes(final_path.text,
                                             strlen(final_path.text),
                                             bytes.data, bytes.size)) {
            committed = false;
        }

        free(bytes.data);
        free(final_path.text);
    }

    free(document_rel);

    if (!committed) {
        mano_package_import_io_rollback_writes(&writes);
    }

    mano_pending_write_list_destroy(&writes);

    return committed;
}
