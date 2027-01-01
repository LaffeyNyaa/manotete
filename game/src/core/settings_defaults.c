#include "manotete/game/core/settings_defaults.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/game/data/json_fields.h"

static const char DASHSCOPE_BOTS_MODEL_ID[] = "qwen3.8-flash";
static const char TOKENHUB_BOTS_MODEL_ID[] = "hy4-flash";
static const char DEEPSEEK_BOTS_MODEL_ID[] = "deepseek-flash";

static bool listed(const char *const *allowed, size_t count,
                   const char *value) {
    for (size_t index = 0U; index < count; ++index) {
        if (strcmp(allowed[index], value) == 0) {
            return true;
        }
    }

    return false;
}

void mano_settings_reset_unknown_provider(
    const char *provider, size_t capacity, const char *const *allowed,
    size_t allowed_count, mano_settings_provider_reset_t reset) {
    if (provider == NULL || *provider == '\0' ||
        listed(allowed, allowed_count, provider)) {
        return;
    }

    const size_t message_size = strlen(reset.field) + 2U + strlen(provider);
    char *message = malloc(message_size + 1U);

    if (message != NULL) {
        snprintf(message, message_size + 1U, "%s: %s", reset.field, provider);

        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logUnexpectedError",
                              message);

        free(message);
    }

    const size_t fallback_size = strlen(reset.fallback);

    if (fallback_size < capacity) {
        memcpy(provider, reset.fallback, fallback_size + 1U);
    }
}

void mano_settings_fill_online_defaults(mano_settings_t *target) {
    if (target == NULL) {
        return;
    }

    if (target->online_tts_provider == NULL ||
        *target->online_tts_provider == '\0') {
        (void)mano_settings_set_text(&target->online_tts_provider,
                                     MANO_DASHSCOPE_PROVIDER_ID,
                                     sizeof(MANO_DASHSCOPE_PROVIDER_ID) - 1U);
    }

    if (target->online_tts_model == NULL || *target->online_tts_model == '\0') {
        const char *model = target->online_tts_provider != NULL &&
                                    strcmp(target->online_tts_provider,
                                           MANO_FISHAUDIO_PROVIDER_ID) == 0
                                ? MANO_FISHAUDIO_TTS_MODEL_ID
                                : MANO_DASHSCOPE_TTS_MODEL_ID;

        (void)mano_settings_set_text(&target->online_tts_model, model,
                                     strlen(model));
    }

    if (target->online_mt_provider == NULL ||
        *target->online_mt_provider == '\0') {
        (void)mano_settings_set_text(&target->online_mt_provider,
                                     MANO_DASHSCOPE_PROVIDER_ID,
                                     sizeof(MANO_DASHSCOPE_PROVIDER_ID) - 1U);
    }

    if (target->online_mt_model == NULL || *target->online_mt_model == '\0') {
        const char *model = target->online_mt_provider != NULL &&
                                    strcmp(target->online_mt_provider,
                                           MANO_TOKENHUB_PROVIDER_ID) == 0
                                ? MANO_TOKENHUB_MT_MODEL_ID
                                : MANO_DASHSCOPE_MT_MODEL_ID;

        (void)mano_settings_set_text(&target->online_mt_model, model,
                                     strlen(model));
    }

    if (target->bots_provider == NULL || *target->bots_provider == '\0') {
        (void)mano_settings_set_text(&target->bots_provider,
                                     MANO_DASHSCOPE_PROVIDER_ID,
                                     sizeof(MANO_DASHSCOPE_PROVIDER_ID) - 1U);
    }

    if (target->bots_model == NULL || *target->bots_model == '\0') {
        const char *model = DASHSCOPE_BOTS_MODEL_ID;

        if (target->bots_provider != NULL) {
            if (strcmp(target->bots_provider, MANO_TOKENHUB_PROVIDER_ID) == 0) {
                model = TOKENHUB_BOTS_MODEL_ID;
            } else if (strcmp(target->bots_provider,
                              MANO_DEEPSEEK_PROVIDER_ID) == 0) {
                model = DEEPSEEK_BOTS_MODEL_ID;
            }
        }

        (void)mano_settings_set_text(&target->bots_model, model, strlen(model));
    }
}

void mano_settings_fill_lobby_defaults(mano_settings_t *target) {
    if (target == NULL) {
        return;
    }

    if (target->lobby_room_name == NULL || target->lobby_room_name[0] == '\0') {
        const char *room_name =
            mano_locale_tr(mano_locale_instance(), "defaultRoomName",
                           sizeof("defaultRoomName") - 1U);

        if (room_name != NULL) {
            (void)mano_settings_set_text(&target->lobby_room_name, room_name,
                                         strlen(room_name));
        }
    }

    if (target->lobby_admin_password == NULL ||
        target->lobby_admin_password[0] == '\0') {
        (void)mano_settings_set_text(&target->lobby_admin_password,
                                     MANO_DEFAULT_ADMIN_PASSWORD,
                                     sizeof(MANO_DEFAULT_ADMIN_PASSWORD) - 1U);
    }
}

static bool has_key(const mano_json_t *root, const char *key) {
    return root != NULL && key != NULL && mano_json_has(root, key, strlen(key));
}

void mano_settings_load_int(const mano_json_t *root, const char *key,
                            const int *target) {
    if (target != NULL && has_key(root, key)) {
        (void)mano_json_fields_read_int(root, key, strlen(key), target);
    }
}

void mano_settings_load_float(const mano_json_t *root, const char *key,
                              const float *target) {
    if (target != NULL && has_key(root, key)) {
        (void)mano_json_fields_read_number(root, key, strlen(key), target);
    }
}

void mano_settings_load_bool(const mano_json_t *root, const char *key,
                             const bool *target) {
    if (target != NULL && has_key(root, key)) {
        (void)mano_json_fields_read_boolean(root, key, strlen(key), target);
    }
}

void mano_settings_load_text(const mano_json_t *root, const char *key,
                             char **target) {
    if (target != NULL && has_key(root, key)) {
        (void)mano_json_fields_text_or(root, key, strlen(key), target);
    }
}

void mano_settings_load_lobby_roles(const mano_json_t *root,
                                    mano_settings_t *target) {
    if (!has_key(root, "lobby_roles")) {
        return;
    }

    const mano_json_t *array =
        mano_json_get(root, "lobby_roles", sizeof("lobby_roles") - 1U);

    mano_lobby_role_list_t roles = {0};

    if (array != NULL && array->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = array->child; item != NULL;
             item = item->next) {
            char *character_id = NULL;

            if (!mano_json_fields_read_string(item, "character_id",
                                              sizeof("character_id") - 1U,
                                              &character_id) ||
                character_id == NULL || *character_id == '\0') {
                free(character_id);
                continue;
            }

            if (roles.count == roles.capacity) {
                const size_t capacity =
                    roles.capacity == 0U ? 8U : roles.capacity * 2U;

                mano_lobby_role_t *items =
                    realloc(roles.items, capacity * sizeof(*items));

                if (items == NULL) {
                    free(character_id);
                    break;
                }

                roles.items = items;
                roles.capacity = capacity;
            }

            bool unique = false;

            (void)mano_json_fields_read_boolean(item, "unique",
                                                sizeof("unique") - 1U, &unique);

            roles.items[roles.count].character_id = character_id;
            roles.items[roles.count].unique = unique;
            ++roles.count;
        }
    }

    for (size_t index = 0U; index < target->lobby_roles.count; ++index) {
        free(target->lobby_roles.items[index].character_id);
    }

    free(target->lobby_roles.items);
    target->lobby_roles = roles;
}

void mano_settings_load_lobby_servers(const mano_json_t *root,
                                      mano_settings_t *target) {
    if (!has_key(root, "lobby_servers")) {
        return;
    }

    const mano_json_t *array =
        mano_json_get(root, "lobby_servers", sizeof("lobby_servers") - 1U);

    mano_lobby_server_list_t servers = {0};

    if (array != NULL && array->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = array->child; item != NULL;
             item = item->next) {
            char *address = NULL;

            if (servers.count >= MANO_LOBBY_SERVER_LIMIT ||
                !mano_json_fields_read_string(
                    item, "address", sizeof("address") - 1U, &address) ||
                address == NULL || *address == '\0') {
                free(address);
                continue;
            }

            if (servers.count == servers.capacity) {
                const size_t capacity =
                    servers.capacity == 0U ? 8U : servers.capacity * 2U;

                mano_lobby_server_t *items =
                    realloc(servers.items, capacity * sizeof(*items));

                if (items == NULL) {
                    free(address);
                    break;
                }

                servers.items = items;
                servers.capacity = capacity;
            }

            char *name = NULL;

            (void)mano_json_fields_text_or(item, "name", sizeof("name") - 1U,
                                           &name);

            servers.items[servers.count].address = address;
            servers.items[servers.count].name = name;
            ++servers.count;
        }
    }

    for (size_t index = 0U; index < target->lobby_servers.count; ++index) {
        free(target->lobby_servers.items[index].address);
        free(target->lobby_servers.items[index].name);
    }

    free(target->lobby_servers.items);
    target->lobby_servers = servers;
}
