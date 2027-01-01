#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/script_parser.h"
#include "manotete/game/data/storage.h"
#include "manotete/game/data/store.h"

typedef struct script_load_context {
    mano_store_t *data;
    const char *directory;
    size_t directory_size;
} script_load_context_t;

static bool visit_script_folder(const char *name, size_t name_size,
                                bool is_directory, void *user) {
    if (!is_directory) {
        return true;
    }

    const script_load_context_t *context = user;

    const mano_text_result_t directory = mano_file_join(
        context->directory, context->directory_size, name, name_size);

    if (directory.status != MANO_OK) {
        return true;
    }

    (void)mano_script_parser_parse_script(
        context->data, directory.text, strlen(directory.text), name, name_size);

    free(directory.text);
    return true;
}

void mano_storage_io_load_scripts(const mano_store_t *data) {
    if (data == NULL) {
        return;
    }

    const char *user_dir = mano_store_user_dir(data);

    const mano_text_result_t directory = mano_file_join(
        user_dir, strlen(user_dir), "scripts", sizeof("scripts") - 1U);

    if (directory.status != MANO_OK) {
        return;
    }

    script_load_context_t context = {data, directory.text,
                                     strlen(directory.text)};

    (void)mano_file_io_entries(directory.text, strlen(directory.text), "", 0U,
                               MANO_FILE_ENTRY_FILTER_DIRECTORIES,
                               visit_script_folder, &context);

    free(directory.text);
}
