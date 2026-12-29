#include "manotete/game/play/room.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room_history_panel.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/play/voice_rules.h"

static void map_destroy(mano_play_map_t *map) {
    free(map->id);
    free(map->name);
    free(map->thumbnail);

    for (size_t i = 0; i < map->scenes.count; ++i) {
        mano_play_scene_t *scene = &map->scenes.items[i];
        free(scene->name);
        free(scene->image);
        free(scene->adjacent.items);
        free(scene->music_id);
    }

    free(map->scenes.items);

    for (size_t i = 0; i < map->musics.count; ++i) {
        mano_play_music_t *music = &map->musics.items[i];
        free(music->id);
        free(music->name);
        free(music->rel);
        free(music->path);
    }

    free(map->musics.items);
}

static void script_line_destroy(mano_play_script_line_t *line) {
    free(line->background);
    free(line->name);
    free(line->text);

    for (size_t i = 0; i < line->actors.count; ++i) {
        free(line->actors.items[i].sprite);
    }

    free(line->actors.items);
    line->actors.items = NULL;
    line->actors.count = 0;
    line->actors.capacity = 0;
}

static float clamp_float(float value, float low, float high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

static const mano_play_scene_t *scene_at(const mano_play_room_t *room,
                                         bool has_scene, int32_t scene_index) {
    if (!has_scene || scene_index < 0 ||
        (size_t)scene_index >= room->map.scenes.count) {
        return NULL;
    }

    return &room->map.scenes.items[scene_index];
}

static bool member_of_shown(const mano_play_room_t *room,
                            const mano_play_player_t *member) {
    const mano_play_shown_t *group = &room->shown;

    if (!group->active || !group->has_scene ||
        member->info.scene != group->scene || member->info.in_game == 0) {
        return false;
    }

    return mano_play_room_group_key(member) == group->anchor;
}

static bool local_scene_of(const mano_play_player_t *members, size_t count,
                           uint32_t self_id, int32_t *out_scene) {
    for (size_t i = 0; i < count; ++i) {
        if (members[i].info.id == self_id) {
            if (members[i].info.scene < 0) {
                return false;
            }

            *out_scene = members[i].info.scene;
            return true;
        }
    }

    return false;
}

static bool floor_separated(const mano_play_room_t *room, bool has_source_scene,
                            int32_t source_scene, bool has_listener_scene,
                            int32_t listener_scene) {
    if (!has_source_scene || !has_listener_scene ||
        source_scene == listener_scene) {
        return false;
    }

    const mano_play_scene_t *source =
        scene_at(room, has_source_scene, source_scene);

    const mano_play_scene_t *listener =
        scene_at(room, has_listener_scene, listener_scene);

    if (source == NULL || listener == NULL) {
        return false;
    }

    return mano_play_voice_floor_blocked(source->position, listener->position);
}

void mano_play_room_init(mano_play_room_t *room) {
    if (room == NULL) {
        return;
    }

    memset(room, 0, sizeof(*room));
    room->global_music_index = MANO_NO_MUSIC_INDEX;
    room->history_next_id = 1ULL;
}

void mano_play_player_list_destroy(mano_play_player_list_t *players) {
    if (players == NULL) {
        return;
    }

    for (size_t i = 0; i < players->count; ++i) {
        mano_play_player_destroy(&players->items[i]);
    }

    free(players->items);
    players->items = NULL;
    players->count = 0;
    players->capacity = 0;
}

void mano_play_room_destroy(mano_play_room_t *room) {
    if (room == NULL) {
        return;
    }

    free(room->room_name);
    free(room->map_id);
    free(room->map_name);
    mano_play_player_list_destroy(&room->players);
    map_destroy(&room->map);
    mano_play_room_history_panel_clear(room);

    for (size_t i = 0; i < room->items.count; ++i) {
        free(room->items.items[i].name);
        free(room->items.items[i].description);
        mano_item_location_destroy(&room->items.items[i].where);
    }

    free(room->items.items);
    free(room->item_display.item_name);
    free(room->item_display.item_description);
    free(room->item_display.actor_name);
    free(room->dialog_speaker_name);
    free(room->dialog_text);
    free(room->moderation_notice);
    free(room->script.name);
    script_line_destroy(&room->script.line);
    mano_play_room_init(room);
}

mano_status_t mano_play_room_apply_room_state(
    mano_play_room_t *room, const mano_message_room_state_t *state,
    bool playing, mano_play_player_list_t *out_removed) {
    if (room == NULL || state == NULL) {
        return MANO_ERR_INVALID;
    }

    if (out_removed != NULL) {
        out_removed->items = NULL;
        out_removed->count = 0;
        out_removed->capacity = 0;
    }

    size_t name_size = 0U;

    const char *room_name =
        mano_wire_text(state->room_name, MANO_NET_NAME_CAPACITY, &name_size);

    (void)mano_play_set_text(&room->room_name, room_name, name_size);

    const char *map_id =
        mano_wire_text(state->map_id, MANO_NET_ID_CAPACITY, &name_size);

    (void)mano_play_set_text(&room->map_id, map_id, name_size);

    const char *map_name =
        mano_wire_text(state->map_name, MANO_NET_NAME_CAPACITY, &name_size);

    (void)mano_play_set_text(&room->map_name, map_name, name_size);

    room->capacity = state->capacity;
    room->voice_synthesis = state->voice_synthesis != 0;
    room->voice_translation = state->voice_translation != 0;
    room->voice_online = state->voice_online != 0;
    room->voice_fish = state->voice_fish != 0;
    room->voice_tone = state->voice_tone != 0;

    const size_t count = state->count < MANO_MAX_PLAYERS ? (size_t)state->count
                                                         : MANO_MAX_PLAYERS;

    mano_play_player_list_t updated = {0};

    updated.items =
        calloc(count == 0U ? 1U : count, sizeof(mano_play_player_t));

    if (updated.items == NULL) {
        return MANO_ERR_ALLOC;
    }

    updated.capacity = count;

    for (size_t i = 0; i < count; ++i) {
        updated.items[i].info = state->players[i];
        ++updated.count;
    }

    for (size_t i = 0; i < updated.count; ++i) {
        mano_play_room_runtime_copy_runtime(
            &updated.items[i], room->players.items, room->players.count);
    }

    if (playing && updated.count > 0U) {
        int32_t local_scene = 0;

        const bool has_local_scene = local_scene_of(
            updated.items, updated.count, room->self_id, &local_scene);

        const mano_play_room_member_lists_t members = {
            .previous = room->players.items,
            .previous_count = room->players.count,
            .updated = updated.items,
            .updated_count = updated.count,
        };

        mano_play_room_emit_room_notices(room, &members, has_local_scene,
                                         local_scene);
    }

    if (out_removed != NULL) {
        for (size_t i = 0; i < room->players.count; ++i) {
            mano_play_player_t *old = &room->players.items[i];
            bool kept = false;

            for (size_t j = 0; j < updated.count; ++j) {
                if (updated.items[j].info.id == old->info.id) {
                    kept = true;
                    break;
                }
            }

            if (kept) {
                continue;
            }

            if (out_removed->count == out_removed->capacity) {
                const size_t capacity = out_removed->capacity == 0U
                                            ? 4U
                                            : out_removed->capacity * 2U;

                mano_play_player_t *items = realloc(
                    out_removed->items, capacity * sizeof(mano_play_player_t));

                if (items == NULL) {
                    continue;
                }

                out_removed->items = items;
                out_removed->capacity = capacity;
            }

            out_removed->items[out_removed->count++] = *old;
            memset(&old->character, 0, sizeof(old->character));
        }
    }

    mano_play_player_list_destroy(&room->players);
    room->players = updated;
    return MANO_OK;
}

mano_status_t mano_play_room_handle_chat(mano_play_room_t *room,
                                         uint32_t speaker, const char *text,
                                         size_t text_size, uint32_t utterance,
                                         bool preset_voiced) {
    if (room == NULL || (text == NULL && text_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    // Every incoming utterance is settled to the shape the room may hold
    // before it reaches the dialog, the history, a notice or a recording.
    const mano_text_result_t clean =
        mano_play_sanitize_room_text(text, text_size);

    if (clean.status != MANO_OK) {
        return clean.status;
    }

    if (clean.text == NULL || clean.text[0] == '\0') {
        free(clean.text);
        return MANO_OK;
    }

    mano_play_player_t *source = mano_play_room_player_by_id(room, speaker);

    if (source == NULL) {
        free(clean.text);
        return MANO_OK;
    }

    int32_t listener_scene = 0;

    const bool has_listener_scene =
        mano_play_room_current_scene(room, &listener_scene);

    // The wire snapshot carries -1 for a player in no scene.
    const bool has_source_scene = source->info.scene >= 0;
    const int32_t source_scene = has_source_scene ? source->info.scene : 0;

    if (floor_separated(room, has_source_scene, source_scene,
                        has_listener_scene, listener_scene)) {
        free(clean.text);
        return MANO_OK;
    }

    const bool other_scene =
        has_source_scene != has_listener_scene ||
        (has_source_scene && source_scene != listener_scene);

    const bool heard = mano_play_audible(room, has_source_scene, source_scene,
                                         has_listener_scene, listener_scene);

    if (room->observer && !heard) {
        free(clean.text);
        return MANO_OK;
    }

    const bool distant = other_scene && heard;
    const mano_text_result_t speaker_name = mano_play_player_name_of(source);

    if (speaker_name.status != MANO_OK) {
        free(clean.text);
        return speaker_name.status;
    }

    if (!distant) {
        uint8_t color[3];
        mano_play_player_color_of(source, color);

        (void)mano_play_set_text(
            &room->dialog_speaker_name, speaker_name.text,
            speaker_name.text != NULL ? strlen(speaker_name.text) : 0U);

        memcpy(room->dialog_color, color, sizeof(room->dialog_color));

        (void)mano_play_set_text(&room->dialog_text, clean.text,
                                 strlen(clean.text));

        ++room->dialog_generation;
        room->dialog_active = true;
        room->dialog_voice = utterance != 0U;
        room->dialog_bot = source->info.bot != 0;
        room->dialog_preset_voiced = preset_voiced;
    }

    const mano_status_t status = mano_play_room_append_history(
        room, source, clean.text, strlen(clean.text), distant, utterance,
        preset_voiced);

    if (distant) {
        mano_play_room_speech_notice(
            room, speaker_name.text,
            speaker_name.text != NULL ? strlen(speaker_name.text) : 0U,
            clean.text, strlen(clean.text));
    }

    if (!distant && has_listener_scene) {
        room->shown = (mano_play_shown_t){
            .active = true,
            .anchor = mano_play_room_group_key(source),
            .has_scene = has_source_scene,
            .scene = source_scene,
            .has_self_scene = true,
            .self_scene = listener_scene,
        };
    }

    free(speaker_name.text);
    free(clean.text);
    return status;
}

mano_status_t mano_play_room_apply_script_state(mano_play_room_t *room,
                                                bool active, const char *name,
                                                size_t name_size,
                                                uint32_t total_lines) {
    if (room == NULL || (name == NULL && name_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    room->script.active = active;

    const mano_text_result_t clean =
        mano_play_sanitize_room_text(name, name_size);

    if (clean.status != MANO_OK) {
        return clean.status;
    }

    (void)mano_play_set_text(&room->script.name, clean.text,
                             clean.text != NULL ? strlen(clean.text) : 0U);

    free(clean.text);
    room->script.total_lines = total_lines;

    if (!active) {
        script_line_destroy(&room->script.line);
        // A script voice's status belongs to the playback, and its Clear
        // message can trail the end broadcast.
        room->voice_status = (mano_play_voice_status_t){0};
    }

    return MANO_OK;
}

void mano_play_room_update_sprite_targets(mano_play_room_t *room) {
    if (room == NULL) {
        return;
    }

    int32_t listener_scene = 0;

    const bool has_listener_scene =
        mano_play_room_current_scene(room, &listener_scene);

    if (room->shown.active && has_listener_scene &&
        (!room->shown.has_self_scene ||
         listener_scene != room->shown.self_scene)) {
        room->shown.active = false;
    }

    size_t members = 0U;

    for (size_t i = 0; i < room->players.count; ++i) {
        if (member_of_shown(room, &room->players.items[i])) {
            ++members;
        }
    }

    size_t slot = 0U;

    for (size_t i = 0; i < room->players.count; ++i) {
        mano_play_player_t *member = &room->players.items[i];

        if (!room->shown.has_scene || member->info.scene != room->shown.scene ||
            member->info.in_game == 0 || !member_of_shown(room, member)) {
            member->target_alpha = 0.0F;
            continue;
        }

        const mano_play_standing_layout_t layout = {members, slot};
        const float position = mano_play_rules_standing_x(&layout);

        if (member->alpha <= 0.05F) {
            member->x = position;
            member->x_velocity = 0.0F;
        }

        member->target_x = position;
        member->target_alpha = 1.0F;
        ++slot;
    }
}

void mano_play_room_update_animations(mano_play_room_t *room, float delta) {
    if (room == NULL) {
        return;
    }

    for (size_t i = 0; i < room->players.count; ++i) {
        mano_play_player_t *member = &room->players.items[i];
        const float alpha_step = delta * MANO_PLAY_STAGE_SPRITE_FADE_RATE;

        if (member->alpha < member->target_alpha) {
            member->alpha = clamp_float(member->alpha + alpha_step, 0.0F,
                                        member->target_alpha);
        } else if (member->alpha > member->target_alpha) {
            member->alpha = clamp_float(member->alpha - alpha_step,
                                        member->target_alpha, 1.0F);
        }

        member->x = mano_anim_spring_step(
            member->x, &member->x_velocity, member->target_x,
            (mano_anim_spring_timing_t){
                .delta_time = delta,
                .omega = MANO_PLAY_STAGE_SPRITE_SLIDE_OMEGA,
            });

        if (member->has_previous_expression) {
            member->expression_fade +=
                delta * MANO_PLAY_STAGE_SPRITE_EXPRESSION_FADE_RATE;

            if (member->expression_fade >= 1.0F) {
                member->expression_fade = 1.0F;
                member->has_previous_expression = false;
            }
        }
    }
}
