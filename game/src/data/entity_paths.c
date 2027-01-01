#include "manotete/game/data/entity_paths.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/text.h"

#define MANO_FOLDER_PREFIX_CAPACITY 128U

static mano_status_t rewrite_member(char **member,
                                    mano_path_prefix_pair_t prefixes) {
    if (*member == NULL) {
        return MANO_OK;
    }

    const mano_text_result_t rewritten =
        mano_rewrite_path_prefix(*member, strlen(*member), prefixes);

    if (rewritten.status != MANO_OK) {
        return rewritten.status;
    }

    const mano_status_t status =
        mano_text_assign(member, rewritten.text, strlen(rewritten.text));

    free(rewritten.text);
    return status;
}

static bool make_prefixes(const char *category, const mano_id_pair_t *rename,
                          char *from, char *to) {
    if (rename == NULL || rename->from == NULL || rename->to == NULL) {
        return false;
    }

    const int from_length = snprintf(from, MANO_FOLDER_PREFIX_CAPACITY,
                                     "%s/%s/", category, rename->from);

    const int to_length = snprintf(to, MANO_FOLDER_PREFIX_CAPACITY, "%s/%s/",
                                   category, rename->to);

    return from_length > 0 &&
           (size_t)from_length < MANO_FOLDER_PREFIX_CAPACITY && to_length > 0 &&
           (size_t)to_length < MANO_FOLDER_PREFIX_CAPACITY;
}

static const char *mapped_id(const char *current,
                             const mano_id_pair_list_t *pairs) {
    if (current == NULL || pairs == NULL) {
        return current;
    }

    for (size_t index = 0U; index < pairs->count; ++index) {
        const mano_id_pair_t *pair = &pairs->items[index];

        if (pair->from != NULL && strcmp(pair->from, current) == 0 &&
            pair->to != NULL) {
            return pair->to;
        }
    }

    return current;
}

void mano_entity_paths_rewrite_character_paths_prefix(
    const mano_character_t *target, mano_path_prefix_pair_t prefixes) {
    if (target == NULL) {
        return;
    }

    (void)rewrite_member(&target->voice, prefixes);

    for (size_t index = 0U; index < target->expressions.count; ++index) {
        (void)rewrite_member(&target->expressions.items[index].sprite,
                             prefixes);
    }

    for (size_t index = 0U; index < target->presets.count; ++index) {
        (void)rewrite_member(&target->presets.items[index].voice, prefixes);
    }
}

void mano_entity_paths_rewrite_character_paths(mano_character_t *target,
                                               const mano_id_pair_t *rename) {
    char from[MANO_FOLDER_PREFIX_CAPACITY];
    char to[MANO_FOLDER_PREFIX_CAPACITY];

    if (!make_prefixes("characters", rename, from, to)) {
        return;
    }

    const mano_path_prefix_pair_t prefixes = {from, strlen(from), to,
                                              strlen(to)};

    mano_entity_paths_rewrite_character_paths_prefix(target, prefixes);
}

void mano_entity_paths_rewrite_map_paths_prefix(
    const mano_map_t *target, mano_path_prefix_pair_t prefixes) {
    if (target == NULL) {
        return;
    }

    (void)rewrite_member(&target->thumbnail, prefixes);

    for (size_t index = 0U; index < target->scenes.count; ++index) {
        (void)rewrite_member(&target->scenes.items[index].image, prefixes);
    }

    for (size_t index = 0U; index < target->musics.count; ++index) {
        (void)rewrite_member(&target->musics.items[index].rel, prefixes);
    }
}

void mano_entity_paths_rewrite_map_paths(mano_map_t *target,
                                         const mano_id_pair_t *rename) {
    char from[MANO_FOLDER_PREFIX_CAPACITY];
    char to[MANO_FOLDER_PREFIX_CAPACITY];

    if (!make_prefixes("maps", rename, from, to)) {
        return;
    }

    const mano_path_prefix_pair_t prefixes = {from, strlen(from), to,
                                              strlen(to)};

    mano_entity_paths_rewrite_map_paths_prefix(target, prefixes);
}

void mano_entity_paths_rewrite_script_voice_paths(
    const mano_script_document_t *target, const mano_id_pair_t *rename) {
    char from[MANO_FOLDER_PREFIX_CAPACITY];
    char to[MANO_FOLDER_PREFIX_CAPACITY];

    if (target == NULL || !make_prefixes("scripts", rename, from, to)) {
        return;
    }

    const mano_path_prefix_pair_t prefixes = {from, strlen(from), to,
                                              strlen(to)};

    for (size_t scene_index = 0U; scene_index < target->scenes.count;
         ++scene_index) {
        mano_script_line_list_t *lines =
            &target->scenes.items[scene_index].lines;

        for (size_t line_index = 0U; line_index < lines->count; ++line_index) {
            (void)rewrite_member(&lines->items[line_index].voice, prefixes);
        }
    }

    // The snapshot documents copy the script's own folder prefix, so a renamed
    // or self-healed script id must repath them too or the next load loses the
    // sprites and music the snapshot captured.
    for (size_t index = 0U; index < target->snapshot.characters.count;
         ++index) {
        mano_entity_paths_rewrite_character_paths_prefix(
            &target->snapshot.characters.items[index], prefixes);
    }

    if (target->snapshot.has_bound_map) {
        mano_entity_paths_rewrite_map_paths_prefix(&target->snapshot.bound_map,
                                                   prefixes);
    }
}

static bool reassign_member(char **member, const mano_id_pair_list_t *pairs) {
    const char *mapped = mapped_id(*member, pairs);

    if (mapped == *member ||
        (mapped != NULL && *member != NULL && strcmp(mapped, *member) == 0)) {
        return false;
    }

    return mano_text_assign(member, mapped,
                            mapped != NULL ? strlen(mapped) : 0U) == MANO_OK;
}

bool mano_entity_paths_rewrite_script_references(
    const mano_script_document_t *target, const mano_id_pair_list_t *characters,
    const mano_id_pair_list_t *maps) {
    if (target == NULL) {
        return false;
    }

    bool changed = reassign_member(&target->map_id, maps);

    for (size_t scene_index = 0U; scene_index < target->scenes.count;
         ++scene_index) {
        mano_script_line_list_t *lines =
            &target->scenes.items[scene_index].lines;

        for (size_t line_index = 0U; line_index < lines->count; ++line_index) {
            mano_script_line_t *line = &lines->items[line_index];

            if (line->speaker != NULL) {
                changed =
                    reassign_member(&line->speaker, characters) || changed;
            }

            for (size_t actor_index = 0U; actor_index < line->actors.count;
                 ++actor_index) {
                changed = reassign_member(
                              &line->actors.items[actor_index].character_id,
                              characters) ||
                          changed;
            }
        }
    }

    return changed;
}
