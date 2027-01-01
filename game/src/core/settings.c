#include "manotete/game/core/settings.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/settings_defaults.h"

static const char *const TTS_PROVIDER_IDS[2] = {
    MANO_DASHSCOPE_PROVIDER_ID,
    MANO_FISHAUDIO_PROVIDER_ID,
};

static const char *const MT_PROVIDER_IDS[2] = {
    MANO_DASHSCOPE_PROVIDER_ID,
    MANO_TOKENHUB_PROVIDER_ID,
};

static const char *const BOTS_PROVIDER_IDS[3] = {
    MANO_DASHSCOPE_PROVIDER_ID,
    MANO_TOKENHUB_PROVIDER_ID,
    MANO_DEEPSEEK_PROVIDER_ID,
};

void mano_settings_init(mano_settings_t *out) {
    if (out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));
    out->display_mode = 1;
    out->music_volume = 0.05F;
    out->voice_volume = 1.0F;
    out->lobby_capacity = 13;
    out->lobby_port = 13131;
}

mano_status_t mano_settings_defaults(mano_settings_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_settings_destroy(out);
    mano_settings_init(out);

    const mano_text_result_t detected =
        mano_locale_detect(mano_locale_instance());

    if (detected.status == MANO_OK && detected.text != NULL) {
        (void)mano_settings_set_text(&out->language, detected.text,
                                     strlen(detected.text));

        (void)mano_locale_set_language(mano_locale_instance(), detected.text,
                                       strlen(detected.text));
    }

    free(detected.text);

    const char *nickname =
        mano_locale_tr(mano_locale_instance(), "defaultNickname",
                       sizeof("defaultNickname") - 1U);

    if (nickname != NULL) {
        (void)mano_settings_set_text(&out->nickname, nickname,
                                     strlen(nickname));
    }

    mano_settings_fill_online_defaults(out);
    mano_settings_fill_lobby_defaults(out);
    return MANO_OK;
}

void mano_settings_destroy(mano_settings_t *settings) {
    if (settings == NULL) {
        return;
    }

    for (size_t index = 0U; index < settings->lobby_roles.count; ++index) {
        free(settings->lobby_roles.items[index].character_id);
    }

    free(settings->lobby_roles.items);

    for (size_t index = 0U; index < settings->lobby_servers.count; ++index) {
        free(settings->lobby_servers.items[index].address);
        free(settings->lobby_servers.items[index].name);
    }

    free(settings->lobby_servers.items);

    free(settings->nickname);
    free(settings->language);
    free(settings->lobby_room_name);
    free(settings->lobby_admin_password);
    free(settings->lobby_character_id);
    free(settings->online_tts_provider);
    free(settings->online_tts_model);
    free(settings->online_tts_key);
    free(settings->online_mt_provider);
    free(settings->online_mt_model);
    free(settings->online_mt_key);
    free(settings->bots_provider);
    free(settings->bots_model);
    free(settings->bots_key);
    memset(settings, 0, sizeof(*settings));
}

mano_status_t mano_settings_set_text(char **slot, const char *text,
                                     size_t size) {
    if (slot == NULL || (text == NULL && size > 0U)) {
        return MANO_ERR_INVALID;
    }

    if (text == NULL || size == 0U) {
        free(*slot);
        *slot = NULL;
        return MANO_OK;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';
    free(*slot);
    *slot = copy;
    return MANO_OK;
}

const char *mano_settings_text(const char *value) {
    return value != NULL ? value : "";
}

mano_status_t mano_settings_set_lobby_roles(mano_lobby_role_list_t *list,
                                            const mano_lobby_role_t *roles,
                                            size_t count) {
    if (list == NULL || (roles == NULL && count > 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_lobby_role_t *items = NULL;

    if (count > 0U) {
        items = calloc(count, sizeof(*items));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        for (size_t index = 0U; index < count; ++index) {
            if (mano_settings_set_text(&items[index].character_id,
                                       roles[index].character_id,
                                       roles[index].character_id != NULL
                                           ? strlen(roles[index].character_id)
                                           : 0U) != MANO_OK) {
                for (size_t done = 0U; done <= index; ++done) {
                    free(items[done].character_id);
                }

                free(items);
                return MANO_ERR_ALLOC;
            }

            items[index].unique = roles[index].unique;
        }
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].character_id);
    }

    free(list->items);
    list->items = items;
    list->count = count;
    list->capacity = count;
    return MANO_OK;
}

static bool json_set_int(mano_json_t *object, const char *key, int value) {
    mano_json_t *child = mano_json_create_number((double)value);

    if (child == NULL) {
        return false;
    }

    if (mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool json_set_float(mano_json_t *object, const char *key, float value) {
    mano_json_t *child = mano_json_create_number((double)value);

    if (child == NULL) {
        return false;
    }

    if (mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool json_set_bool(mano_json_t *object, const char *key, bool value) {
    mano_json_t *child = mano_json_create_bool(value);

    if (child == NULL) {
        return false;
    }

    if (mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool json_set_text(mano_json_t *object, const char *key,
                          const char *value) {
    const char *text = mano_settings_text(value);
    mano_json_t *child = mano_json_create_string(text, strlen(text));

    if (child == NULL) {
        return false;
    }

    if (mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

bool mano_settings_load(mano_settings_t *target, const char *path) {
    if (target == NULL || path == NULL) {
        return false;
    }

    const mano_text_result_t text = mano_file_io_read_text(path, strlen(path));

    if (text.status != MANO_OK || text.text == NULL) {
        return false;
    }

    mano_json_t *root = NULL;

    const bool parsed =
        mano_json_parse(text.text, strlen(text.text), &root) == MANO_OK;

    free(text.text);

    if (!parsed) {
        return false;
    }

    mano_settings_load_int(root, "display_mode", &target->display_mode);
    mano_settings_load_float(root, "music_volume", &target->music_volume);
    mano_settings_load_float(root, "voice_volume", &target->voice_volume);
    mano_settings_load_text(root, "nickname", &target->nickname);
    mano_settings_load_bool(root, "show_fps", &target->show_fps);
    mano_settings_load_text(root, "language", &target->language);
    mano_settings_load_bool(root, "voice_synthesis", &target->voice_synthesis);

    mano_settings_load_bool(root, "voice_translation",
                            &target->voice_translation);

    mano_settings_load_text(root, "lobby_room_name", &target->lobby_room_name);
    mano_settings_load_int(root, "lobby_capacity", &target->lobby_capacity);

    mano_settings_load_text(root, "lobby_admin_password",
                            &target->lobby_admin_password);

    mano_settings_load_int(root, "lobby_port", &target->lobby_port);

    mano_settings_load_text(root, "lobby_character_id",
                            &target->lobby_character_id);

    mano_settings_load_bool(root, "lobby_host_roles",
                            &target->lobby_host_roles);

    mano_settings_load_bool(root, "online_mt", &target->online_mt);

    mano_settings_load_text(root, "online_tts_provider",
                            &target->online_tts_provider);

    mano_settings_load_text(root, "online_tts_model",
                            &target->online_tts_model);

    mano_settings_load_text(root, "online_tts_key", &target->online_tts_key);

    mano_settings_load_text(root, "online_mt_provider",
                            &target->online_mt_provider);

    mano_settings_load_text(root, "online_mt_model", &target->online_mt_model);
    mano_settings_load_text(root, "online_mt_key", &target->online_mt_key);
    mano_settings_load_bool(root, "bots", &target->bots);
    mano_settings_load_text(root, "bots_provider", &target->bots_provider);
    mano_settings_load_text(root, "bots_model", &target->bots_model);
    mano_settings_load_text(root, "bots_key", &target->bots_key);
    mano_settings_load_lobby_roles(root, target);
    mano_settings_load_lobby_servers(root, target);

    const mano_settings_provider_reset_t tts_reset = {
        .field = "online_tts_provider",
        .fallback = MANO_DASHSCOPE_PROVIDER_ID,
    };

    const mano_settings_provider_reset_t mt_reset = {
        .field = "online_mt_provider",
        .fallback = MANO_DASHSCOPE_PROVIDER_ID,
    };

    const mano_settings_provider_reset_t bots_reset = {
        .field = "bots_provider",
        .fallback = MANO_DASHSCOPE_PROVIDER_ID,
    };

    if (target->online_tts_provider != NULL) {
        mano_settings_reset_unknown_provider(
            target->online_tts_provider,
            strlen(target->online_tts_provider) + 1U, TTS_PROVIDER_IDS, 2U,
            tts_reset);
    }

    if (target->online_mt_provider != NULL) {
        mano_settings_reset_unknown_provider(
            target->online_mt_provider, strlen(target->online_mt_provider) + 1U,
            MT_PROVIDER_IDS, 2U, mt_reset);
    }

    if (target->bots_provider != NULL) {
        mano_settings_reset_unknown_provider(target->bots_provider,
                                             strlen(target->bots_provider) + 1U,
                                             BOTS_PROVIDER_IDS, 3U, bots_reset);
    }

    mano_settings_fill_online_defaults(target);
    mano_settings_fill_lobby_defaults(target);
    mano_json_destroy(root);
    return true;
}

/// Restricts the settings file to its owner: the stored online keys must not
/// stay readable by every local account. Windows keeps its own ACL model, so
/// the call is a no-op there.
static void settings_restrict_permissions(const char *path) {
#ifndef _WIN32
    if (path == NULL || chmod(path, S_IRUSR | S_IWUSR) != 0) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logFileWriteFailed",
                              path != NULL ? path : "");
    }
#else
    (void)path;
#endif
}

bool mano_settings_save(const mano_settings_t *source, const char *path) {
    if (source == NULL || path == NULL) {
        return false;
    }

    mano_json_t *root = mano_json_create_object();

    if (root == NULL) {
        return false;
    }

    bool ok =
        json_set_int(root, "display_mode", source->display_mode) &&
        json_set_float(root, "music_volume", source->music_volume) &&
        json_set_float(root, "voice_volume", source->voice_volume) &&
        json_set_text(root, "nickname", source->nickname) &&
        json_set_bool(root, "show_fps", source->show_fps) &&
        json_set_text(root, "language", source->language) &&
        json_set_bool(root, "voice_synthesis", source->voice_synthesis) &&
        json_set_bool(root, "voice_translation", source->voice_translation) &&
        json_set_text(root, "lobby_room_name", source->lobby_room_name) &&
        json_set_int(root, "lobby_capacity", source->lobby_capacity) &&
        json_set_text(root, "lobby_admin_password",
                      source->lobby_admin_password) &&
        json_set_int(root, "lobby_port", source->lobby_port) &&
        json_set_text(root, "lobby_character_id", source->lobby_character_id) &&
        json_set_bool(root, "lobby_host_roles", source->lobby_host_roles) &&
        json_set_bool(root, "online_mt", source->online_mt) &&
        json_set_text(root, "online_tts_provider",
                      source->online_tts_provider) &&
        json_set_text(root, "online_tts_model", source->online_tts_model) &&
        json_set_text(root, "online_tts_key", source->online_tts_key) &&
        json_set_text(root, "online_mt_provider", source->online_mt_provider) &&
        json_set_text(root, "online_mt_model", source->online_mt_model) &&
        json_set_text(root, "online_mt_key", source->online_mt_key) &&
        json_set_bool(root, "bots", source->bots) &&
        json_set_text(root, "bots_provider", source->bots_provider) &&
        json_set_text(root, "bots_model", source->bots_model) &&
        json_set_text(root, "bots_key", source->bots_key);

    mano_json_t *roles = mano_json_create_array();
    mano_json_t *servers = mano_json_create_array();

    if (ok && (roles == NULL || servers == NULL)) {
        ok = false;
    }

    if (ok) {
        for (size_t index = 0U; index < source->lobby_roles.count; ++index) {
            mano_json_t *item = mano_json_create_object();

            if (item == NULL ||
                !json_set_text(item, "character_id",
                               source->lobby_roles.items[index].character_id) ||
                !json_set_bool(item, "unique",
                               source->lobby_roles.items[index].unique) ||
                mano_json_array_push(roles, item) != MANO_OK) {
                mano_json_destroy(item);
                ok = false;
                break;
            }
        }
    }

    if (ok) {
        for (size_t index = 0U; index < source->lobby_servers.count; ++index) {
            const mano_lobby_server_t *entry =
                &source->lobby_servers.items[index];

            if (entry->address == NULL || *entry->address == '\0') {
                continue;
            }

            mano_json_t *item = mano_json_create_object();

            if (item == NULL ||
                !json_set_text(item, "address", entry->address) ||
                !json_set_text(item, "name", entry->name) ||
                mano_json_array_push(servers, item) != MANO_OK) {
                mano_json_destroy(item);
                ok = false;
                break;
            }
        }
    }

    if (ok) {
        ok = mano_json_set(root, "lobby_roles", sizeof("lobby_roles") - 1U,
                           roles) == MANO_OK;

        if (ok) {
            roles = NULL;

            ok =
                mano_json_set(root, "lobby_servers",
                              sizeof("lobby_servers") - 1U, servers) == MANO_OK;

            if (ok) {
                servers = NULL;
            }
        }
    }

    if (ok) {
        const mano_text_result_t dumped = mano_json_dump(root);

        if (dumped.status == MANO_OK && dumped.text != NULL) {
            ok = mano_file_io_write_atomic_text(path, strlen(path), dumped.text,
                                                strlen(dumped.text)) == MANO_OK;

            if (ok) {
                settings_restrict_permissions(path);
            }
        } else {
            ok = false;
        }

        free(dumped.text);
    }

    mano_json_destroy(roles);
    mano_json_destroy(servers);
    mano_json_destroy(root);
    return ok;
}
