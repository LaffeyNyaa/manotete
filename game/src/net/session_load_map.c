#include "manotete/game/net/session_load_map.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_load.h"
#include "manotete/game/net/session_private.h"

static void mano_session_map_push_scene(mano_session_t *session,
                                        const mano_json_t *item) {
    mano_scene_t parsed;
    memset(&parsed, 0, sizeof(parsed));

    if (mano_model_json_scene_from_json(item, &parsed) != MANO_OK) {
        return;
    }

    if (parsed.image != NULL && parsed.image[0] != '\0') {
        char *resolved = mano_session_private_resource_path(
            session, 0U, parsed.image, strlen(parsed.image));

        if (resolved != NULL) {
            free(parsed.image);
            parsed.image = resolved;
        }
    }

    mano_play_room_t *room = mano_session_room(session);

    if (room == NULL) {
        free(parsed.name);
        free(parsed.image);
        free(parsed.music_id);
        MANO_NET_LIST_DESTROY(&parsed.adjacent);
        return;
    }

    mano_play_scene_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.name = parsed.name;
    entry.image = parsed.image;
    memcpy(entry.position, parsed.position, sizeof(entry.position));
    entry.yaw = parsed.yaw;
    entry.indoor_echo = parsed.indoor_echo;
    entry.adjacent.items = parsed.adjacent.items;
    entry.adjacent.count = parsed.adjacent.count;
    entry.adjacent.capacity = parsed.adjacent.capacity;
    entry.music_id = parsed.music_id;
    MANO_NET_LIST_PUSH(&room->map.scenes, entry);
}

static void mano_session_map_push_music(mano_session_t *session,
                                        const mano_json_t *item) {
    mano_music_track_t parsed;
    memset(&parsed, 0, sizeof(parsed));

    if (mano_model_json_music_from_json(item, &parsed) != MANO_OK) {
        return;
    }

    if (parsed.rel != NULL && parsed.rel[0] != '\0') {
        char *resolved = mano_session_private_resource_path(
            session, 0U, parsed.rel, strlen(parsed.rel));

        if (resolved != NULL) {
            free(parsed.rel);
            parsed.rel = resolved;
        }
    }

    mano_play_room_t *room = mano_session_room(session);

    if (room == NULL) {
        free(parsed.id);
        free(parsed.name);
        free(parsed.rel);
        return;
    }

    mano_play_music_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.id = parsed.id;
    entry.name = parsed.name;
    entry.rel = parsed.rel;

    entry.path = parsed.rel != NULL
                     ? mano_net_str_dup(parsed.rel, strlen(parsed.rel))
                     : NULL;

    entry.gain = parsed.gain;
    entry.global = parsed.global;
    MANO_NET_LIST_PUSH(&room->map.musics, entry);
}

void mano_session_load_map_scene(mano_session_t *session, const char *text,
                                 size_t size) {
    if (session == NULL || text == NULL || size == 0U) {
        return;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(text, size, &root) == MANO_OK && root != NULL) {
        mano_session_map_push_scene(session, root);
    }

    mano_json_destroy(root);
}

void mano_session_load_map_scenes(mano_session_t *session, const char *text,
                                  size_t size) {
    if (session == NULL || text == NULL || size == 0U) {
        return;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(text, size, &root) != MANO_OK || root == NULL) {
        mano_json_destroy(root);
        return;
    }

    const mano_json_t *scenes = mano_json_get(root, "scenes", 6U);

    if (scenes != NULL && scenes->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = scenes->child; item != NULL;
             item = item->next) {
            if (item->kind == MANO_JSON_OBJECT) {
                mano_session_map_push_scene(session, item);
            }
        }
    }

    mano_json_destroy(root);
}

void mano_session_load_map_music(mano_session_t *session, const char *text,
                                 size_t size) {
    if (session == NULL || text == NULL || size == 0U) {
        return;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(text, size, &root) == MANO_OK && root != NULL) {
        mano_session_map_push_music(session, root);
    }

    mano_json_destroy(root);
}

void mano_session_load_map_musics(mano_session_t *session, const char *text,
                                  size_t size) {
    if (session == NULL || text == NULL || size == 0U) {
        return;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(text, size, &root) != MANO_OK || root == NULL) {
        mano_json_destroy(root);
        return;
    }

    const mano_json_t *musics = mano_json_get(root, "musics", 6U);

    if (musics != NULL && musics->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = musics->child; item != NULL;
             item = item->next) {
            if (item->kind == MANO_JSON_OBJECT) {
                mano_session_map_push_music(session, item);
            }
        }
    }

    mano_json_destroy(root);
}

mano_status_t mano_session_map_load(mano_session_t *session) {
    if (session == NULL) {
        return MANO_ERR_IO;
    }

    mano_play_room_t *room = mano_session_room(session);

    if (room == NULL) {
        return MANO_ERR_IO;
    }

    if (room->map_loaded) {
        return MANO_OK;
    }

    if (room->map_id == NULL || room->map_id[0] == '\0') {
        return MANO_ERR_IO;
    }

    char *rel = mano_map_json_rel(room->map_id, strlen(room->map_id));

    if (rel == NULL) {
        return MANO_ERR_IO;
    }

    const mano_text_result_t text =
        mano_session_private_resource_text(session, 0U, rel, strlen(rel));

    free(rel);

    if (text.status != MANO_OK || text.text == NULL) {
        free(text.text);
        return MANO_ERR_IO;
    }

    const bool loaded =
        mano_session_load_parse_map(text.text, strlen(text.text), &room->map) ==
        MANO_OK;

    free(text.text);

    if (!loaded) {
        return MANO_ERR_IO;
    }

    char *id_copy = room->map_id != NULL
                        ? mano_net_str_dup(room->map_id, strlen(room->map_id))
                        : NULL;

    if (room->map.id == NULL) {
        room->map.id = id_copy;
    } else {
        free(id_copy);
    }

    if (room->map.name == NULL && room->map_name != NULL) {
        room->map.name =
            mano_net_str_dup(room->map_name, strlen(room->map_name));
    }

    if (room->map.thumbnail == NULL &&
        ((mano_session_context_t *)mano_session_context(session))
                ->thumbnail_path != NULL) {
        const char *thumb =
            ((mano_session_context_t *)mano_session_context(session))
                ->thumbnail_path;

        room->map.thumbnail = mano_net_str_dup(thumb, strlen(thumb));
    }

    room->map_loaded = true;
    return MANO_OK;
}
