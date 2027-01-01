#include "manotete/game/ui/menu_scene_choice.h"

#include "manotete/game/play/room_types.h"

static uint32_t next_random(uint32_t *seed) {
    uint32_t value = *seed;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *seed = value;
    return value;
}

static bool scene_has_player(const mano_play_room_t *room, int scene) {
    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_message_player_t *info = &room->players.items[index].info;

        if (info->in_game != 0U && info->scene == scene) {
            return true;
        }
    }

    return false;
}

static bool random_scene(const mano_play_room_t *room, bool has_exclude,
                         int exclude, bool require_player, uint32_t *seed,
                         int *out_scene) {
    size_t candidates = 0U;
    bool chosen = false;

    for (size_t index = 0U; index < room->map.scenes.count; ++index) {
        const int scene = (int)index;

        if (has_exclude && exclude == scene) {
            continue;
        }

        if (require_player && !scene_has_player(room, scene)) {
            continue;
        }

        ++candidates;

        if (next_random(seed) % candidates == 0U) {
            *out_scene = scene;
            chosen = true;
        }
    }

    return chosen;
}

bool mano_menu_scene_choose(const mano_play_room_t *room,
                            mano_camera_scene_choice_t choice,
                            const uint32_t *seed, int *out_scene) {
    if (choice.has_speaking &&
        (size_t)choice.speaking < room->map.scenes.count) {
        *out_scene = choice.speaking;
        return true;
    }

    if (random_scene(room, choice.has_current, choice.current, true, seed,
                     out_scene)) {
        return true;
    }

    if (choice.has_current && scene_has_player(room, choice.current)) {
        return false;
    }

    return random_scene(room, choice.has_current, choice.current, false, seed,
                        out_scene);
}
