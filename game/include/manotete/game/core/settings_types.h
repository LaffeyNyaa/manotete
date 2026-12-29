#ifndef MANO_GAME_CORE_SETTINGS_TYPES_H
#define MANO_GAME_CORE_SETTINGS_TYPES_H

#include <stdbool.h>
#include <stddef.h>

/// Maximum number of saved join targets; a hand-edited settings file cannot
/// grow the join list without limit.
#define MANO_LOBBY_SERVER_LIMIT 64U

/// One role prepared for the host's room. `character_id` is owned, NULL when
/// empty.
typedef struct mano_lobby_role {
    char *character_id;
    bool unique;
} mano_lobby_role_t;

/// The saved lobby roles, in saved order.
typedef struct mano_lobby_role_list {
    mano_lobby_role_t *items;
    size_t count;
    size_t capacity;
} mano_lobby_role_list_t;

/// One saved join target: its canonical `host:port` address and the room name
/// it last reported. Both texts are owned, NULL when empty.
typedef struct mano_lobby_server {
    char *address;
    char *name;
} mano_lobby_server_t;

/// The saved-server list, in the order entries were added.
typedef struct mano_lobby_server_list {
    mano_lobby_server_t *items;
    size_t count;
    size_t capacity;
} mano_lobby_server_list_t;

/// The saved options file as one aggregate POD. Every text pointer is an owned
/// NUL-terminated block, NULL when empty; release with `mano_settings_destroy`.
typedef struct mano_settings {
    mano_lobby_role_list_t lobby_roles;
    mano_lobby_server_list_t lobby_servers;
    char *nickname;
    char *language;
    char *lobby_room_name;
    char *lobby_admin_password;
    char *lobby_character_id;
    char *online_tts_provider;
    char *online_tts_model;
    char *online_tts_key;
    char *online_mt_provider;
    char *online_mt_model;
    char *online_mt_key;
    char *bots_provider;
    char *bots_model;
    char *bots_key;
    int display_mode;
    float music_volume;
    float voice_volume;
    int lobby_capacity;
    int lobby_port;
    bool show_fps;
    bool voice_synthesis;
    bool voice_translation;
    bool lobby_host_roles;
    bool online_mt;
    bool bots;
} mano_settings_t;

#endif // MANO_GAME_CORE_SETTINGS_TYPES_H
