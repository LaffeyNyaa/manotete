#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package_import_steps.h"
#include "manotete/game/data/package_import_types.h"
#include "manotete/game/data/package_shared.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

#define MANO_JSON_FIELD(key) key, sizeof(key) - 1U

static bool rewrite_field(mano_json_t *object, const char *key, size_t key_size,
                          mano_path_prefix_pair_t prefixes) {
    if (object == NULL || object->kind != MANO_JSON_OBJECT) {
        return true;
    }

    const mano_json_t *found = mano_json_get(object, key, key_size);

    if (found == NULL) {
        return true;
    }

    if (found->kind != MANO_JSON_STRING || found->text == NULL) {
        return false;
    }

    const mano_text_result_t rewritten =
        mano_rewrite_path_prefix(found->text, found->text_size, prefixes);

    if (rewritten.status != MANO_OK) {
        return false;
    }

    // A field the package never staged under its own root either points
    // outside the library or names a file the package does not carry; letting
    // it through would publish whatever the path resolves to on this machine.
    bool ok =
        rewritten.text[0] == '\0' ||
        mano_package_io_is_entity_asset(rewritten.text, strlen(rewritten.text),
                                        prefixes.to, prefixes.to_size);

    if (ok) {
        mano_json_t *replacement =
            mano_json_create_string(rewritten.text, strlen(rewritten.text));

        ok = replacement != NULL &&
             mano_json_set(object, key, key_size, replacement) == MANO_OK;

        if (!ok) {
            mano_json_destroy(replacement);
        }
    }

    free(rewritten.text);
    return ok;
}

static bool rewrite_list_field(mano_json_t *document, const char *list_key,
                               size_t list_key_size, const char *field_key,
                               size_t field_key_size,
                               mano_path_prefix_pair_t prefixes) {
    mano_json_t *list = NULL;

    for (mano_json_t *node = document->child; node != NULL; node = node->next) {
        if (node->key_size == list_key_size &&
            memcmp(node->key, list_key, list_key_size) == 0) {
            list = node;
            break;
        }
    }

    if (list == NULL) {
        return true;
    }

    if (list->kind != MANO_JSON_ARRAY) {
        return false;
    }

    for (mano_json_t *item = list->child; item != NULL; item = item->next) {
        if (item->kind == MANO_JSON_OBJECT &&
            !rewrite_field(item, field_key, field_key_size, prefixes)) {
            return false;
        }
    }

    return true;
}

static bool set_json_text(mano_json_t *object, const char *key,
                          const char *text) {
    mano_json_t *child = mano_json_create_string(
        text != NULL ? text : "", text != NULL ? strlen(text) : 0U);

    if (child == NULL) {
        return false;
    }

    if (mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

#define REWRITE_FIELD(obj, key, prefixes)                                      \
    rewrite_field((obj), key, sizeof(key) - 1U, (prefixes))
#define REWRITE_LIST(obj, list_key, field_key, prefixes)                       \
    rewrite_list_field((obj), list_key, sizeof(list_key) - 1U, field_key,      \
                       sizeof(field_key) - 1U, (prefixes))

static bool rewrite_entity_document(mano_json_t *document,
                                    mano_package_kind_t kind,
                                    mano_path_prefix_pair_t prefixes,
                                    const char *destination) {
    if (document == NULL || document->kind != MANO_JSON_OBJECT) {
        return false;
    }

    bool ok = set_json_text(document, "id", destination) &&
              set_json_text(document, "name", destination);

    if (kind == MANO_PACKAGE_KIND_CHARACTER) {
        return ok && REWRITE_FIELD(document, "voice", prefixes) &&
               REWRITE_LIST(document, "expressions", "sprite", prefixes) &&
               REWRITE_LIST(document, "presets", "voice", prefixes);
    }

    return ok && REWRITE_FIELD(document, "thumbnail", prefixes) &&
           REWRITE_LIST(document, "scenes", "image", prefixes) &&
           REWRITE_LIST(document, "musics", "rel", prefixes);
}

bool mano_package_import_rewrite_payloads(const mano_package_staging_t *plan,
                                          mano_package_kind_t kind,
                                          mano_path_prefix_pair_t prefixes,
                                          const char *destination) {
    for (size_t index = 0U; index < plan->count; ++index) {
        mano_package_payload_t *payload = &plan->items[index];

        if (strcmp(payload->staged, plan->entity_relative) != 0) {
            continue;
        }

        mano_json_t *document = NULL;

        if (mano_json_parse((const char *)payload->data, payload->size,
                            &document) != MANO_OK) {
            return false;
        }

        const bool ok =
            rewrite_entity_document(document, kind, prefixes, destination);

        const mano_text_result_t text =
            ok ? mano_json_dump(document)
               : (mano_text_result_t){MANO_ERR_PARSE, NULL};

        mano_json_destroy(document);

        if (text.status != MANO_OK) {
            free(text.text);
            return false;
        }

        unsigned char *replacement =
            malloc(text.text != NULL ? strlen(text.text) : 0U);

        if (replacement == NULL && text.text != NULL && text.text[0] != '\0') {
            free(text.text);
            return false;
        }

        if (text.text != NULL && text.text[0] != '\0') {
            memcpy(replacement, text.text, strlen(text.text));
        }

        free(payload->data);
        payload->data = replacement;
        payload->size = text.text != NULL ? strlen(text.text) : 0U;
        free(text.text);
        return true;
    }

    return false;
}
