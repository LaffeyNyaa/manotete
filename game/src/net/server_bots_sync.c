#include "manotete/game/net/server_bots_sync.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_character_parser.h"
#include "manotete/game/net/bot_voice_wait_queue.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_bots_status.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_play.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"

mano_uint32_list_t mano_orphaned_bot_ids(const mano_server_bot_list_t *bots,
                                         const mano_server_peer_list_t *peers) {
    mano_uint32_list_t result = {0};

    if (bots == NULL) {
        return result;
    }

    for (size_t index = 0U; index < bots->count; ++index) {
        const uint32_t provider = bots->items[index].resource_peer;
        bool present = false;

        if (peers != NULL) {
            for (size_t peer = 0U; peer < peers->count; ++peer) {
                if (peers->items[peer].id == provider) {
                    present = true;
                    break;
                }
            }
        }

        if (!present) {
            MANO_NET_LIST_PUSH(&result, bots->items[index].player_id);
        }
    }

    return result;
}

bool mano_server_catalog_rel_available(mano_server_data_t *data, uint32_t owner,
                                       const char *rel, size_t rel_size) {
    if (data == NULL || rel == NULL || rel_size == 0U) {
        return false;
    }

    const mano_server_catalog_entry_t *entry =
        mano_server_catalog_find(data, owner, rel, rel_size);

    if (entry == NULL) {
        return false;
    }

    mano_server_resource_t *resource =
        mano_server_resource_by_hash(data, entry->hash);

    if (resource == NULL) {
        return false;
    }

    if (!resource->available) {
        resource->check_delay_ms = MANO_SERVER_RESOURCE_CHECK_INTERVAL_MS;
        resource->check_ticks = 0ULL;
    }

    return resource->available;
}

const char *mano_server_catalog_resource_path(mano_server_data_t *data,
                                              uint32_t owner, const char *rel,
                                              size_t rel_size) {
    if (data == NULL || rel == NULL || rel_size == 0U) {
        return NULL;
    }

    const mano_server_catalog_entry_t *entry =
        mano_server_catalog_find(data, owner, rel, rel_size);

    if (entry == NULL) {
        return NULL;
    }

    mano_server_resource_t *resource =
        mano_server_resource_by_hash(data, entry->hash);

    if (resource == NULL) {
        return NULL;
    }

    if (!resource->available) {
        resource->check_delay_ms = MANO_SERVER_RESOURCE_CHECK_INTERVAL_MS;
        resource->check_ticks = 0ULL;
        return NULL;
    }

    return resource->path[0] != '\0' ? resource->path : NULL;
}

mano_server_role_t *mano_bot_held_role(mano_server_data_t *data,
                                       const mano_server_bot_t *bot) {
    if (data == NULL || bot == NULL || !bot->has_role_index ||
        bot->role_index >= data->roles.count) {
        return NULL;
    }

    mano_server_role_t *role = &data->roles.items[bot->role_index];

    return role->holder == bot->player_id ? role : NULL;
}

static void resolve_media(mano_server_data_t *data, mano_server_bot_t *bot,
                          char **media, const char *rel) {
    if (media == NULL || rel == NULL || rel[0] == '\0') {
        return;
    }

    if (!mano_bot_media_needs_resolve(*media != NULL ? *media : "",
                                      *media != NULL ? strlen(*media) : 0U, rel,
                                      strlen(rel))) {
        return;
    }

    const char *path = mano_server_catalog_resource_path(
        data, bot->resource_peer, rel, strlen(rel));

    if (path == NULL) {
        return;
    }

    char *copy = mano_net_str_dup(path, strlen(path));

    if (copy != NULL) {
        free(*media);
        *media = copy;
    }
}

void mano_bot_resolve_media_paths(mano_server_data_t *data,
                                  mano_server_bot_t *bot) {
    if (data == NULL || bot == NULL) {
        return;
    }

    resolve_media(data, bot, &bot->character.voice, bot->character.voice_rel);

    for (size_t index = 0U; index < bot->character.presets.count; ++index) {
        mano_preset_t *preset = &bot->character.presets.items[index];
        resolve_media(data, bot, &preset->voice, preset->voice);
    }
}

void mano_bot_take_role(mano_server_bots_t *controller, mano_server_bot_t *bot,
                        mano_server_role_t *role) {
    if (controller == NULL || bot == NULL || role == NULL || !role->unique) {
        return;
    }

    mano_server_data_t *data = mano_server_bots_private_data(controller);
    mano_server_state_t *state = mano_server_bots_private_state(controller);
    role->holder = bot->player_id;

    if (data != NULL) {
        for (size_t index = 0U; index < data->peers.count; ++index) {
            if (data->peers.items[index].info.stand == role->virtual_id) {
                data->peers.items[index].info.stand = bot->player_id;
            }
        }
    }

    for (size_t index = 0U; index < role->history.count; ++index) {
        const mano_server_history_line_t *line = &role->history.items[index];

        mano_server_bot_push_entry(
            state, bot, MANO_BOT_ENTRY_KIND_HEARD, line->name,
            mano_text_length(line->name, sizeof(line->name)), line->text,
            mano_text_length(line->text, sizeof(line->text)));
    }

    mano_server_roles_broadcast(state);
}

void mano_bot_publish_character(mano_server_data_t *data,
                                const char *character_id) {
    /* Host-library files are offered by the session before any peer joins;
       character publishes have nothing to add when that catalog is present. */
    (void)data;
    (void)character_id;
}

void mano_collect_bot_publishes(mano_server_data_t *data) { (void)data; }

static bool sprites_available(mano_server_data_t *data,
                              const mano_server_bot_t *bot) {
    for (size_t index = 0U; index < bot->parsed.sprite_rels.count; ++index) {
        const char *rel = bot->parsed.sprite_rels.items[index];

        if (rel != NULL && !mano_server_catalog_rel_available(
                               data, bot->resource_peer, rel, strlen(rel))) {
            return false;
        }
    }

    return true;
}

static void copy_expressions(mano_server_bot_t *bot) {
    for (size_t index = 0U; index < bot->expressions_count; ++index) {
        free(bot->expressions[index]);
    }

    free(bot->expressions);
    bot->expressions = NULL;
    bot->expressions_count = 0U;

    if (bot->parsed.expressions.count == 0U) {
        return;
    }

    bot->expressions =
        calloc(bot->parsed.expressions.count, sizeof(*bot->expressions));

    if (bot->expressions == NULL) {
        return;
    }

    for (size_t index = 0U; index < bot->parsed.expressions.count; ++index) {
        const char *name = bot->parsed.expressions.items[index].name;

        if (name != NULL) {
            bot->expressions[bot->expressions_count++] =
                mano_net_str_dup(name, strlen(name));
        }
    }
}

mano_status_t mano_bot_enter(mano_server_bots_t *controller,
                             mano_server_bot_t *bot) {
    if (controller == NULL || bot == NULL ||
        bot->status != MANO_BOT_STATUS_WAITINGSYNC) {
        return MANO_ERR_INVALID;
    }

    mano_server_data_t *data = mano_server_bots_private_data(controller);
    mano_server_state_t *state = mano_server_bots_private_state(controller);

    if (data == NULL || bot->character_id == NULL) {
        return MANO_ERR_INVALID;
    }

    char *json_rel =
        mano_character_json_rel(bot->character_id, strlen(bot->character_id));

    if (json_rel == NULL) {
        return MANO_ERR_INVALID;
    }

    /* A role-only host still has a character id to locate its document. */

    const size_t rel_size = strlen(json_rel);

    const mano_server_catalog_entry_t *entry =
        mano_server_catalog_find(data, bot->resource_peer, json_rel, rel_size);

    if (!mano_server_catalog_rel_available(data, bot->resource_peer, json_rel,
                                           rel_size) ||
        entry == NULL) {
        free(json_rel);
        return MANO_ERR_INVALID;
    }

    if (!bot->parsed_valid ||
        mano_net_hash_equal(bot->parsed_hash, entry->hash) != MANO_OK) {
        const char *path = mano_server_catalog_resource_path(
            data, bot->resource_peer, json_rel, rel_size);

        if (path == NULL) {
            free(json_rel);
            return MANO_ERR_INVALID;
        }

        const mano_text_result_t read =
            mano_file_io_read_text(path, strlen(path));

        if (read.status != MANO_OK || read.text == NULL) {
            free(json_rel);
            return MANO_ERR_INVALID;
        }

        mano_bot_character_data_t fresh;
        memset(&fresh, 0, sizeof(fresh));

        if (mano_bot_parse_character(&fresh, read.text, strlen(read.text)) !=
            MANO_OK) {
            mano_bot_character_data_destroy(&fresh);
            free(read.text);
            free(json_rel);
            return MANO_ERR_INVALID;
        }

        free(read.text);
        mano_bot_character_data_destroy(&bot->parsed);
        bot->parsed = fresh;
        memcpy(bot->parsed_hash, entry->hash, sizeof(bot->parsed_hash));
        bot->parsed_valid = true;
    }

    free(json_rel);

    if (!sprites_available(data, bot)) {
        return MANO_ERR_INVALID;
    }

    if (bot->parsed.voice_rel != NULL && bot->parsed.voice_rel[0] != '\0' &&
        !mano_server_catalog_rel_available(data, bot->resource_peer,
                                           bot->parsed.voice_rel,
                                           strlen(bot->parsed.voice_rel))) {
        return MANO_ERR_INVALID;
    }

    if (bot->parsed.name != NULL && bot->parsed.name[0] != '\0') {
        free(bot->character_name);

        bot->character_name =
            mano_net_str_dup(bot->parsed.name, strlen(bot->parsed.name));
    }

    memcpy(bot->color, bot->parsed.color, sizeof(bot->color));
    free(bot->persona);

    bot->persona = mano_net_str_dup(
        bot->parsed.persona != NULL ? bot->parsed.persona : "",
        bot->parsed.persona != NULL ? strlen(bot->parsed.persona) : 0U);

    free(bot->background);
    bot->background = NULL;

    copy_expressions(bot);

    bot->character.gender = (mano_gender_kind_t)bot->parsed.gender;
    bot->character.humanoid = bot->parsed.humanoid;
    bot->character.speech_language = bot->parsed.speech_language;
    free(bot->character.voice_rel);

    bot->character.voice_rel = mano_net_str_dup(
        bot->parsed.voice_rel != NULL ? bot->parsed.voice_rel : "",
        bot->parsed.voice_rel != NULL ? strlen(bot->parsed.voice_rel) : 0U);

    mano_bot_resolve_media_paths(data, bot);

    free(bot->character.id);

    bot->character.id =
        mano_net_str_dup(bot->character_id, strlen(bot->character_id));

    bot->character.loaded = true;
    mano_bot_refresh_identity(bot);

    mano_server_role_t *role = mano_bot_held_role(data, bot);
    bot->status = MANO_BOT_STATUS_JOINED;
    bot->info.joined = 1U;
    bot->info.in_game = 1U;
    bot->info.synced = 1U;
    bot->info.stand = 0U;
    bot->info.expression = role != NULL ? role->info.expression : 0U;

    bot->info.scene = role != NULL && role->unique
                          ? role->info.scene
                          : mano_server_spawn_scene(data);

    if (role != NULL) {
        role->info.scene = bot->info.scene;
    }

    if (state != NULL) {
        (void)mano_server_play_sync_room(state);
        mano_server_broadcast_room(state);
        mano_server_bot_announce(state, bot);

        mano_bot_observe_join(
            state, bot->character_name,
            bot->character_name != NULL ? strlen(bot->character_name) : 0U,
            bot->player_id);
    }

    const char *provider = NULL;
    const char *model = NULL;
    const char *key = NULL;
    mano_server_bots_private_credentials(controller, &provider, &model, &key);
    mano_bot_brain_prepare(bot, provider, model, key);
    return MANO_OK;
}

void mano_server_bots_sync(mano_server_bots_t *controller,
                           const mano_server_peer_list_t *peers) {
    if (controller == NULL) {
        return;
    }

    const mano_uint32_list_t orphans =
        mano_orphaned_bot_ids(mano_server_bots_list(controller), peers);

    for (size_t index = 0U; index < orphans.count; ++index) {
        mano_server_bots_remove(controller, orphans.items[index]);
    }

    free(orphans.items);
}
