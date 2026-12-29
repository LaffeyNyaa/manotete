#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/game.h"

static char *mano_editor_sanitize_component(const char *value) {
    const size_t size = value != NULL ? strlen(value) : 0U;
    char *result = malloc(size + 1U);

    if (result == NULL) {
        return NULL;
    }

    for (size_t index = 0; index < size; ++index) {
        const unsigned char byte = (unsigned char)value[index];

        const bool unsafe = value[index] == '<' || value[index] == '>' ||
                            value[index] == ':' || value[index] == '"' ||
                            value[index] == '/' || value[index] == '\\' ||
                            value[index] == '|' || value[index] == '?' ||
                            value[index] == '*' || byte < 0x20U;

        result[index] = unsafe ? '_' : value[index];
    }

    size_t end = size;

    while (end != 0U && (result[end - 1U] == '.' || result[end - 1U] == ' ')) {
        --end;
    }

    result[end] = '\0';

    return result;
}

mano_text_result_t mano_game_package_export_filename(const char *name,
                                                     const char *id,
                                                     const char *extension) {
    if (extension == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    const size_t extension_size = strlen(extension);

    char *base = mano_editor_sanitize_component(
        name != NULL && name[0] != '\0' ? name : id);

    if (base == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (!mano_file_has_extension(base, strlen(base), extension,
                                 extension_size)) {
        const size_t base_size = strlen(base);
        char *with_extension = realloc(base, base_size + extension_size + 1U);

        if (with_extension == NULL) {
            free(base);
            return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
        }

        base = with_extension;
        memcpy(base + base_size, extension, extension_size + 1U);
    }

    return (mano_text_result_t){MANO_OK, base};
}
