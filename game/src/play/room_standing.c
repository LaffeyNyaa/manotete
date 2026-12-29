#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/play/voice_rules.h"

static const mano_play_scene_t *scene_at(const mano_play_room_t *room,
                                         bool has_scene, int32_t scene_index) {
    if (!has_scene || scene_index < 0 ||
        (size_t)scene_index >= room->map.scenes.count) {
        return NULL;
    }

    return &room->map.scenes.items[scene_index];
}

bool mano_play_listed(const mano_play_player_t *member) {
    return member != NULL && member->info.joined != 0 &&
           member->info.virtual_role == 0;
}

bool mano_play_standing_counts(const mano_message_player_t *presence) {
    return presence != NULL && presence->in_game != 0 &&
           presence->observer == 0;
}

uint32_t mano_play_standing_anchor(const mano_message_player_t *presence) {
    if (presence == NULL) {
        return 0U;
    }

    if (presence->stand != 0U && presence->stand != presence->id) {
        return presence->stand;
    }

    return presence->id;
}

size_t mano_play_standing_group_size(const mano_message_player_t *room,
                                     size_t room_count, uint32_t anchor,
                                     int32_t scene) {
    size_t count = 0U;

    for (size_t i = 0; i < room_count; ++i) {
        if (mano_play_standing_counts(&room[i]) && room[i].scene == scene &&
            mano_play_standing_anchor(&room[i]) == anchor) {
            ++count;
        }
    }

    return count;
}

uint32_t mano_play_standing_join_anchor(const mano_message_player_t *room,
                                        size_t room_count,
                                        const mano_message_player_t *moving,
                                        const mano_message_player_t *target,
                                        size_t limit) {
    if (!mano_play_standing_counts(moving) ||
        !mano_play_standing_counts(target) || target->scene != moving->scene) {
        return 0U;
    }

    const uint32_t anchor = mano_play_standing_anchor(target);

    if (mano_play_standing_anchor(moving) == anchor) {
        return anchor;
    }

    if (mano_play_standing_group_size(room, room_count, anchor,
                                      moving->scene) >= limit) {
        return 0U;
    }

    return anchor;
}

uint32_t
mano_play_standing_leave_anchor(const mano_message_player_t *room,
                                size_t room_count,
                                const mano_message_player_t *departing) {
    if (departing == NULL) {
        return 0U;
    }

    const uint32_t anchor = mano_play_standing_anchor(departing);

    if (anchor != departing->id) {
        return 0U;
    }

    uint32_t adopt = 0U;

    for (size_t i = 0; i < room_count; ++i) {
        const mano_message_player_t *presence = &room[i];

        if (presence->id == departing->id ||
            !mano_play_standing_counts(presence) ||
            presence->scene != departing->scene ||
            mano_play_standing_anchor(presence) != anchor) {
            continue;
        }

        if (adopt == 0U || presence->id < adopt) {
            adopt = presence->id;
        }
    }

    return adopt;
}

uint32_t mano_play_standing_adopted(const mano_message_player_t *companion,
                                    uint32_t adopt) {
    return companion != NULL && companion->id == adopt ? 0U : adopt;
}

mano_play_player_t *mano_play_room_player_by_id(mano_play_room_t *room,
                                                uint32_t id) {
    if (room == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < room->players.count; ++i) {
        if (room->players.items[i].info.id == id) {
            return &room->players.items[i];
        }
    }

    return NULL;
}

const mano_play_player_t *
mano_play_room_player_by_id_const(const mano_play_room_t *room, uint32_t id) {
    if (room == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < room->players.count; ++i) {
        if (room->players.items[i].info.id == id) {
            return &room->players.items[i];
        }
    }

    return NULL;
}

mano_play_player_t *mano_play_room_self(mano_play_room_t *room) {
    return room == NULL || room->self_id == 0U
               ? NULL
               : mano_play_room_player_by_id(room, room->self_id);
}

const mano_play_player_t *
mano_play_room_self_const(const mano_play_room_t *room) {
    return room == NULL || room->self_id == 0U
               ? NULL
               : mano_play_room_player_by_id_const(room, room->self_id);
}

bool mano_play_room_current_scene(const mano_play_room_t *room,
                                  int32_t *out_scene) {
    if (room == NULL || out_scene == NULL) {
        return false;
    }

    const mano_play_player_t *local = mano_play_room_self_const(room);

    if (local == NULL) {
        if (room->has_listener_scene) {
            *out_scene = room->listener_scene;
            return true;
        }

        return false;
    }

    // The wire snapshot carries -1 for a player in no scene.
    if (local->info.scene < 0) {
        return false;
    }

    *out_scene = local->info.scene;
    return true;
}

uint32_t mano_play_room_people_count(const mano_play_room_t *room) {
    if (room == NULL) {
        return 0U;
    }

    uint32_t count = 0U;

    for (size_t i = 0; i < room->players.count; ++i) {
        if (mano_play_listed(&room->players.items[i])) {
            ++count;
        }
    }

    return count;
}

mano_text_result_t mano_play_room_scene_image(const mano_play_room_t *room,
                                              bool has_scene, int scene_index) {
    if (room == NULL || !has_scene || scene_index < 0 ||
        (size_t)scene_index >= room->map.scenes.count) {
        return (mano_text_result_t){MANO_OK, NULL};
    }

    const char *image = room->map.scenes.items[scene_index].image;
    char *copy = NULL;

    const mano_status_t status =
        mano_play_set_text(&copy, image, image != NULL ? strlen(image) : 0U);

    return (mano_text_result_t){status, copy};
}

uint32_t mano_play_room_group_key(const mano_play_player_t *member) {
    return member != NULL ? mano_play_standing_anchor(&member->info) : 0U;
}

bool mano_play_room_same_group(const mano_play_player_t *first,
                               const mano_play_player_t *second) {
    return mano_play_room_group_key(first) == mano_play_room_group_key(second);
}

size_t mano_play_room_group_size(const mano_play_room_t *room, uint32_t key) {
    if (room == NULL) {
        return 0U;
    }

    size_t count = 0U;

    for (size_t i = 0; i < room->players.count; ++i) {
        if (mano_play_room_group_key(&room->players.items[i]) == key) {
            ++count;
        }
    }

    return count;
}

uint32_t mano_play_room_cooldown_remaining(const mano_play_room_t *room,
                                           uint64_t now_ms) {
    if (room == NULL) {
        return 0U;
    }

    int32_t scene = 0;

    if (!mano_play_room_current_scene(room, &scene) || scene < 0 ||
        (size_t)scene >= MANO_MAX_SCENES) {
        return 0U;
    }

    const uint64_t until = room->cooldown_until[scene];

    if (until <= now_ms) {
        return 0U;
    }

    return (uint32_t)(until - now_ms);
}

bool mano_play_audible(const mano_play_room_t *room, bool has_source_scene,
                       int32_t source_scene, bool has_listener_scene,
                       int32_t listener_scene) {
    if (!has_source_scene || !has_listener_scene ||
        source_scene == listener_scene) {
        return true;
    }

    const mano_play_scene_t *source =
        scene_at(room, has_source_scene, source_scene);

    const mano_play_scene_t *listener =
        scene_at(room, has_listener_scene, listener_scene);

    if (source == NULL || listener == NULL) {
        return false;
    }

    const mano_voice_listener_t at_listener = {
        .position = {listener->position[0], listener->position[1],
                     listener->position[2]},
        .yaw = 0.0F,
        .context = 0ULL,
    };

    const mano_voice_gains_t gains =
        mano_play_compute_voice_gains(source->position, &at_listener, 1.0F);

    return gains.left > 0.0F || gains.right > 0.0F;
}
