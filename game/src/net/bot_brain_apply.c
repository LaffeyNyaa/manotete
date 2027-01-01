#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/tool_call_applier.h"

static mano_status_t json_string_field(const char *arguments,
                                       size_t arguments_size, const char *name,
                                       size_t name_size, char **out) {
    if (arguments == NULL || name == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(arguments, arguments_size, &root) != MANO_OK ||
        root == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_json_t *field = mano_json_get(root, name, name_size);
    bool ok = field != NULL && field->kind == MANO_JSON_STRING;

    char *copy =
        ok ? mano_net_str_dup(field->text,
                              field->text != NULL ? strlen(field->text) : 0U)
           : NULL;

    mano_json_destroy(root);

    if (copy == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = copy;
    return MANO_OK;
}

char *mano_bot_tool_argument(const char *arguments, size_t arguments_size,
                             const char *name, size_t name_size) {
    char *out = NULL;
    (void)json_string_field(arguments, arguments_size, name, name_size, &out);
    return out;
}

static bool raw_number_is_integer(const char *arguments, size_t arguments_size,
                                  const char *name, size_t name_size) {
    if (arguments == NULL || name == NULL) {
        return true;
    }

    for (size_t index = 0U; index + name_size + 1U < arguments_size; ++index) {
        if (arguments[index] != '"' ||
            memcmp(arguments + index + 1U, name, name_size) != 0 ||
            arguments[index + 1U + name_size] != '"') {
            continue;
        }

        size_t cursor = index + name_size + 2U;

        while (cursor < arguments_size &&
               (arguments[cursor] == ' ' || arguments[cursor] == '\t' ||
                arguments[cursor] == '\n' || arguments[cursor] == '\r')) {
            ++cursor;
        }

        if (cursor >= arguments_size || arguments[cursor] != ':') {
            continue;
        }

        ++cursor;

        while (cursor < arguments_size &&
               (arguments[cursor] == ' ' || arguments[cursor] == '\t' ||
                arguments[cursor] == '\n' || arguments[cursor] == '\r')) {
            ++cursor;
        }

        for (size_t at = cursor; at < arguments_size && arguments[at] != ',' &&
                                 arguments[at] != '}' && arguments[at] != ' ' &&
                                 arguments[at] != '\t' &&
                                 arguments[at] != '\n' && arguments[at] != '\r';
             ++at) {
            if (arguments[at] == '.' || arguments[at] == 'e' ||
                arguments[at] == 'E') {
                return false;
            }
        }

        return true;
    }

    return true;
}

bool mano_bot_tool_uint_argument(const char *arguments, size_t arguments_size,
                                 const char *name, size_t name_size,
                                 uint32_t *out) {
    if (arguments == NULL || name == NULL || out == NULL) {
        return false;
    }

    if (!raw_number_is_integer(arguments, arguments_size, name, name_size)) {
        return false;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(arguments, arguments_size, &root) != MANO_OK ||
        root == NULL) {
        return false;
    }

    const mano_json_t *field = mano_json_get(root, name, name_size);
    bool ok = false;
    double value = 0.0;

    if (field != NULL && field->kind == MANO_JSON_NUMBER &&
        field->value.number > 0.0 && field->value.number <= 4294967295.0) {
        value = field->value.number;
        ok = (double)(uint32_t)value == value;
    }

    mano_json_destroy(root);

    if (ok) {
        *out = (uint32_t)value;
    }

    return ok;
}

mano_bot_action_t
mano_bot_apply_tool_calls(const mano_chat_tool_call_list_t *calls,
                          const mano_map_t *map, int32_t scene,
                          const mano_bot_repertoire_t *repertoire) {
    return mano_tool_call_apply(calls, map, scene, repertoire);
}

int32_t *mano_bot_path_to_scene(const mano_map_t *map, int32_t from, int32_t to,
                                size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (map == NULL || from < 0 || to < 0 || from == to ||
        (size_t)from >= map->scenes.count || (size_t)to >= map->scenes.count) {
        return NULL;
    }

    const size_t count = map->scenes.count;
    int32_t *parent = malloc(count * sizeof(*parent));
    uint8_t *visited = calloc(count, sizeof(*visited));
    int32_t *queue = malloc(count * sizeof(*queue));

    if (parent == NULL || visited == NULL || queue == NULL) {
        free(parent);
        free(visited);
        free(queue);
        return NULL;
    }

    for (size_t index = 0U; index < count; ++index) {
        parent[index] = -1;
    }

    size_t head = 0U;
    size_t tail = 0U;
    queue[tail++] = from;
    visited[from] = 1U;

    while (head < tail && !visited[to]) {
        const int32_t current = queue[head++];
        const size_t current_idx = (size_t)current;

        for (size_t i = 0U; i < map->scenes.items[current_idx].adjacent.count;
             ++i) {
            const int32_t next =
                map->scenes.items[current_idx].adjacent.items[i];

            if (next < 0 || (size_t)next >= count || visited[next]) {
                continue;
            }

            visited[next] = 1U;
            parent[next] = current;
            queue[tail++] = next;
        }
    }

    if (!visited[to]) {
        free(parent);
        free(visited);
        free(queue);
        return NULL;
    }

    int32_t *path = malloc(count * sizeof(*path));
    size_t path_count = 0U;

    if (path != NULL) {
        for (int32_t step = to; step != from && step >= 0;
             step = parent[step]) {
            path[path_count++] = step;
        }

        for (size_t i = 0U; i < path_count / 2U; ++i) {
            const int32_t tmp = path[i];
            path[i] = path[path_count - 1U - i];
            path[path_count - 1U - i] = tmp;
        }
    }

    free(parent);
    free(visited);
    free(queue);

    if (out_count != NULL) {
        *out_count = path_count;
    }

    return path;
}
