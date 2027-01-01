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

typedef struct mano_import_prefixes {
    char *from;
    size_t from_size;
    char *to;
    size_t to_size;
    bool active;
} mano_import_prefixes_t;

static void mano_import_prefixes_destroy(mano_import_prefixes_t *prefixes) {
    free(prefixes->from);
    free(prefixes->to);
    prefixes->from = NULL;
    prefixes->to = NULL;
    prefixes->from_size = 0U;
    prefixes->to_size = 0U;
    prefixes->active = false;
}

static bool mano_import_prefixes_init(mano_import_prefixes_t *out,
                                      const char *from, size_t from_size,
                                      const char *to, size_t to_size) {
    out->from = malloc(from_size + 1U);
    out->to = malloc(to_size + 1U);

    if (out->from == NULL || out->to == NULL) {
        mano_import_prefixes_destroy(out);
        return false;
    }

    if (from_size != 0U) {
        memcpy(out->from, from, from_size);
    }

    if (to_size != 0U) {
        memcpy(out->to, to, to_size);
    }

    out->from[from_size] = '\0';
    out->to[to_size] = '\0';
    out->from_size = from_size;
    out->to_size = to_size;
    out->active = true;

    return true;
}

static mano_path_prefix_pair_t
mano_import_prefix_pair(const mano_import_prefixes_t *prefixes) {
    const mano_path_prefix_pair_t pair = {
        .from = prefixes->from,
        .from_size = prefixes->from_size,
        .to = prefixes->to,
        .to_size = prefixes->to_size,
    };

    return pair;
}

static bool mano_import_valid_prefix_id(const char *id, size_t size) {
    return id == NULL || size == 0U || mano_id_usable(id, size);
}

bool mano_package_import_io_rewrite_imported_paths(
    const mano_script_document_t *imported,
    const mano_package_payload_list_t *payloads, const char *old_id,
    size_t old_id_size, const char *destination, size_t destination_size,
    const char *old_map_id, size_t old_map_id_size, const char *new_map_id,
    size_t new_map_id_size) {
    // Both ids become path prefixes below, so a packaged id that is itself a
    // path could steer the rewrite outside the script folder.
    if (!mano_import_valid_prefix_id(old_id, old_id_size) ||
        !mano_import_valid_prefix_id(old_map_id, old_map_id_size) ||
        !mano_import_valid_prefix_id(new_map_id, new_map_id_size) ||
        imported == NULL || payloads == NULL) {
        return false;
    }

    const char *script_prefix = "scripts/";
    const size_t script_prefix_size = strlen(script_prefix);
    const size_t script_from_size = script_prefix_size + old_id_size + 1U;
    const size_t script_to_size = script_prefix_size + destination_size + 1U;
    char *script_from = malloc(script_from_size + 1U);
    char *script_to = malloc(script_to_size + 1U);
    mano_import_prefixes_t script_prefixes = {NULL, 0U, NULL, 0U, false};
    mano_import_prefixes_t map_prefixes = {NULL, 0U, NULL, 0U, false};
    bool ok = script_from != NULL && script_to != NULL;

    if (ok) {
        memcpy(script_from, script_prefix, script_prefix_size);

        if (old_id_size != 0U) {
            memcpy(script_from + script_prefix_size, old_id, old_id_size);
        }

        script_from[script_prefix_size + old_id_size] = '/';
        script_from[script_from_size] = '\0';

        memcpy(script_to, script_prefix, script_prefix_size);
        memcpy(script_to + script_prefix_size, destination, destination_size);
        script_to[script_prefix_size + destination_size] = '/';
        script_to[script_to_size] = '\0';

        ok = mano_import_prefixes_init(&script_prefixes, script_from,
                                       script_from_size, script_to,
                                       script_to_size);
    }

    if (ok && old_map_id_size != 0U && new_map_id_size != 0U) {
        const char *maps_prefix = "maps/";
        const size_t maps_prefix_size = strlen(maps_prefix);
        const size_t from_size = maps_prefix_size + old_map_id_size + 1U;
        const size_t to_size = maps_prefix_size + new_map_id_size + 1U;
        char *from = malloc(from_size + 1U);
        char *to = malloc(to_size + 1U);

        if (from != NULL && to != NULL) {
            memcpy(from, maps_prefix, maps_prefix_size);
            memcpy(from + maps_prefix_size, old_map_id, old_map_id_size);
            from[maps_prefix_size + old_map_id_size] = '/';
            from[from_size] = '\0';

            memcpy(to, maps_prefix, maps_prefix_size);
            memcpy(to + maps_prefix_size, new_map_id, new_map_id_size);
            to[maps_prefix_size + new_map_id_size] = '/';
            to[to_size] = '\0';

            ok = mano_import_prefixes_init(&map_prefixes, from, from_size, to,
                                           to_size);
        }

        free(from);
        free(to);
    }

    if (ok) {
        const mano_path_prefix_pair_t pair =
            mano_import_prefix_pair(&script_prefixes);

        for (size_t scene = 0; scene < imported->scenes.count && ok; ++scene) {
            const mano_script_scene_entry_t *entry =
                &imported->scenes.items[scene];

            for (size_t line = 0; line < entry->lines.count && ok; ++line) {
                const char *voice = entry->lines.items[line].voice;

                if (voice == NULL) {
                    continue;
                }

                const mano_text_result_t rewritten =
                    mano_rewrite_path_prefix(voice, strlen(voice), pair);

                if (rewritten.status != MANO_OK) {
                    ok = false;
                    break;
                }

                // A voice the package never staged under the script's own
                // root would resolve outside the library once imported.
                const bool safe = rewritten.text[0] == '\0' ||
                                  mano_archive_safe_relative(
                                      rewritten.text, strlen(rewritten.text));

                const mano_status_t assigned =
                    safe ? mano_text_assign(&imported->scenes.items[scene]
                                                 .lines.items[line]
                                                 .voice,
                                            rewritten.text,
                                            strlen(rewritten.text))
                         : MANO_ERR_INVALID;

                free(rewritten.text);
                ok = assigned == MANO_OK;
            }
        }
    }

    if (ok) {
        const mano_path_prefix_pair_t script_pair =
            mano_import_prefix_pair(&script_prefixes);

        const mano_path_prefix_pair_t map_pair =
            mano_import_prefix_pair(&map_prefixes);

        for (size_t index = 0; index < payloads->count; ++index) {
            mano_package_payload_t *payload = &payloads->items[index];

            mano_text_result_t rewritten = mano_rewrite_path_prefix(
                payload->path, strlen(payload->path), script_pair);

            if (rewritten.status != MANO_OK) {
                ok = false;
                break;
            }

            if (map_prefixes.active) {
                char *next_path = NULL;

                const mano_text_result_t mapped = mano_rewrite_path_prefix(
                    rewritten.text, strlen(rewritten.text), map_pair);

                if (mapped.status == MANO_OK) {
                    next_path = rewritten.text;
                    rewritten.text = NULL;
                } else {
                    ok = false;
                }

                free(rewritten.text);
                rewritten.text = next_path;

                if (!ok) {
                    break;
                }
            }

            const bool safe = mano_archive_safe_relative(
                rewritten.text, strlen(rewritten.text));

            const size_t size = strlen(rewritten.text);
            char *owned = safe ? malloc(size + 1U) : NULL;

            if (owned != NULL) {
                memcpy(owned, rewritten.text, size + 1U);
                free(payload->path);
                payload->path = owned;
            } else {
                ok = false;
            }

            free(rewritten.text);

            if (!ok) {
                break;
            }
        }
    }

    mano_import_prefixes_destroy(&script_prefixes);
    mano_import_prefixes_destroy(&map_prefixes);
    free(script_from);
    free(script_to);

    return ok;
}

bool mano_package_import_io_adopt_import_names(
    const mano_script_document_t *imported,
    const mano_package_payload_list_t *payloads, const char *destination,
    size_t destination_size, const char *old_map_id, size_t old_map_id_size,
    const char *new_map_id, size_t new_map_id_size) {
    if (imported == NULL || destination == NULL) {
        return false;
    }

    char *old_id = NULL;

    if (mano_text_clone(imported->id, &old_id) != MANO_OK) {
        return false;
    }

    const size_t old_id_size = old_id != NULL ? strlen(old_id) : 0U;

    if (mano_text_assign(&imported->id, destination, destination_size) !=
            MANO_OK ||
        mano_text_assign(&imported->name, destination, destination_size) !=
            MANO_OK) {
        free(old_id);
        return false;
    }

    if (old_map_id_size != 0U && new_map_id_size != 0U &&
        mano_text_equals(imported->map_id, old_map_id, old_map_id_size) &&
        mano_text_assign(&imported->map_id, new_map_id, new_map_id_size) !=
            MANO_OK) {
        free(old_id);
        return false;
    }

    const bool ok = mano_package_import_io_rewrite_imported_paths(
        imported, payloads, old_id, old_id_size, destination, destination_size,
        old_map_id, old_map_id_size, new_map_id, new_map_id_size);

    free(old_id);

    return ok;
}

void mano_package_import_io_rewrite_snapshot_payloads(
    const mano_package_payload_list_t *payloads, const char *destination,
    size_t destination_size, const char *old_id, size_t old_id_size) {
    if (payloads == NULL || destination == NULL) {
        return;
    }

    const char *script_prefix = "scripts/";
    const size_t script_prefix_size = strlen(script_prefix);
    const size_t from_size = script_prefix_size + old_id_size + 1U;
    const size_t to_size = script_prefix_size + destination_size + 1U;
    char *from = malloc(from_size + 1U);
    char *to = malloc(to_size + 1U);
    mano_import_prefixes_t prefixes = {NULL, 0U, NULL, 0U, false};

    if (from == NULL || to == NULL) {
        free(from);
        free(to);
        return;
    }

    memcpy(from, script_prefix, script_prefix_size);

    if (old_id_size != 0U) {
        memcpy(from + script_prefix_size, old_id, old_id_size);
    }

    from[script_prefix_size + old_id_size] = '/';
    from[from_size] = '\0';

    memcpy(to, script_prefix, script_prefix_size);
    memcpy(to + script_prefix_size, destination, destination_size);
    to[script_prefix_size + destination_size] = '/';
    to[to_size] = '\0';

    if (!mano_import_prefixes_init(&prefixes, from, from_size, to, to_size)) {
        free(from);
        free(to);
        return;
    }

    const char *suffix = "/character.json";
    const size_t suffix_size = strlen(suffix);
    char *characters = malloc(to_size + strlen("snapshot/characters/") + 1U);
    char *map_document = malloc(to_size + strlen("snapshot/map/map.json") + 1U);

    if (characters != NULL && map_document != NULL) {
        memcpy(characters, to, to_size);

        memcpy(characters + to_size, "snapshot/characters/",
               strlen("snapshot/characters/") + 1U);

        memcpy(map_document, to, to_size);

        memcpy(map_document + to_size, "snapshot/map/map.json",
               strlen("snapshot/map/map.json") + 1U);

        const size_t characters_size = strlen(characters);
        const size_t map_document_size = strlen(map_document);
        const mano_path_prefix_pair_t pair = mano_import_prefix_pair(&prefixes);

        for (size_t index = 0; index < payloads->count; ++index) {
            mano_package_payload_t *payload = &payloads->items[index];
            const size_t path_size = strlen(payload->path);
            bool is_character = false;

            bool is_map =
                path_size == map_document_size &&
                memcmp(payload->path, map_document, map_document_size) == 0;

            size_t id_begin = 0U;
            size_t id_end = 0U;

            if (path_size > characters_size + suffix_size &&
                memcmp(payload->path, characters, characters_size) == 0 &&
                memcmp(payload->path + path_size - suffix_size, suffix,
                       suffix_size) == 0) {
                is_character = true;
                id_begin = characters_size;
                id_end = path_size - suffix_size;
            }

            if (!is_character && !is_map) {
                continue;
            }

            mano_json_t *root = NULL;

            if (mano_json_parse((const char *)payload->data, payload->size,
                                &root) != MANO_OK) {
                continue;
            }

            const bool rewritten =
                is_character
                    ? mano_script_snapshot_rewrite_character_json(
                          root, payload->path + id_begin, id_end - id_begin,
                          pair)
                    : mano_script_snapshot_rewrite_map_json(root, pair);

            if (rewritten) {
                const mano_text_result_t dumped = mano_json_dump(root);

                if (dumped.status == MANO_OK) {
                    uint8_t *next = malloc(strlen(dumped.text) + 1U);

                    if (next != NULL) {
                        memcpy(next, dumped.text, strlen(dumped.text) + 1U);
                        free(payload->data);
                        payload->data = next;
                        payload->size = strlen(dumped.text);
                    }
                }

                free(dumped.text);
            }

            mano_json_destroy(root);
        }
    }

    free(characters);
    free(map_document);
    mano_import_prefixes_destroy(&prefixes);
    free(from);
    free(to);
}
