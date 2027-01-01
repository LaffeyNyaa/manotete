#include <stdlib.h>
#include <string.h>

#include "manotete/game/data/character.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/game/recording/replay_state_helpers.h"

#define MANO_REPLAY_NO_MUSIC_INDEX UINT32_MAX

void mano_replay_state_base_room(mano_play_room_t *target,
                                 const mano_replay_source_t *source,
                                 uint64_t history_revision_seed) {
    mano_play_room_init(target);
    target->observer = true;
    target->self_id = 0U;
    target->map_id = mano_replay_copy_cstr(source->map.id);
    target->map_name = mano_replay_copy_cstr(source->map.name);
    target->map_loaded = source->map.scenes.count > 0U;
    target->next_history_revision = history_revision_seed;
    target->has_listener_scene = source->map.scenes.count > 0U;
    target->listener_scene = 0;

    if (source->map.has_spawn_scene &&
        (size_t)source->map.spawn_scene < source->map.scenes.count) {
        target->listener_scene = source->map.spawn_scene;
    }

    // Clone the map's owned fields into the room's map.
    target->map.id = mano_replay_copy_cstr(source->map.id);
    target->map.name = mano_replay_copy_cstr(source->map.name);
    target->map.thumbnail = mano_replay_copy_cstr(source->map.thumbnail);
    target->map.has_spawn_scene = source->map.has_spawn_scene;
    target->map.spawn_scene = source->map.spawn_scene;

    for (size_t i = 0U; i < source->map.scenes.count; ++i) {
        const mano_play_scene_t *s = &source->map.scenes.items[i];
        mano_play_scene_t *d = NULL;

        if (!mano_replay_list_reserve((void **)&target->map.scenes.items,
                                      &target->map.scenes.capacity,
                                      target->map.scenes.count + 1U,
                                      sizeof(*target->map.scenes.items))) {
            break;
        }

        d = &target->map.scenes.items[target->map.scenes.count++];
        memset(d, 0, sizeof(*d));
        d->name = mano_replay_copy_cstr(s->name);
        d->image = mano_replay_copy_cstr(s->image);
        memcpy(d->position, s->position, sizeof(d->position));
        d->yaw = s->yaw;
        d->indoor_echo = s->indoor_echo;
        d->music_id = mano_replay_copy_cstr(s->music_id);

        if (s->adjacent.count > 0U) {
            d->adjacent.items =
                malloc(s->adjacent.count * sizeof(*d->adjacent.items));

            if (d->adjacent.items != NULL) {
                d->adjacent.count = s->adjacent.count;
                d->adjacent.capacity = s->adjacent.count;

                memcpy(d->adjacent.items, s->adjacent.items,
                       s->adjacent.count * sizeof(*d->adjacent.items));
            }
        }
    }

    for (size_t i = 0U; i < source->map.musics.count; ++i) {
        const mano_play_music_t *s = &source->map.musics.items[i];

        if (!mano_replay_list_reserve((void **)&target->map.musics.items,
                                      &target->map.musics.capacity,
                                      target->map.musics.count + 1U,
                                      sizeof(*target->map.musics.items))) {
            break;
        }

        mano_play_music_t *d =
            &target->map.musics.items[target->map.musics.count++];

        memset(d, 0, sizeof(*d));
        d->id = mano_replay_copy_cstr(s->id);
        d->name = mano_replay_copy_cstr(s->name);
        d->rel = mano_replay_copy_cstr(s->rel);
        d->path = mano_replay_copy_cstr(s->path);
        d->gain = s->gain;
        d->global = s->global;
    }
}

void mano_replay_state_attach_characters(
    mano_play_room_t *target, const mano_play_character_t *characters,
    size_t character_count) {
    for (size_t i = 0U; i < target->players.count; ++i) {
        mano_play_player_t *member = &target->players.items[i];
        const char *id = member->info.character_id;

        if (id[0] == '\0') {
            continue;
        }

        if (member->character.loaded && member->character.id != NULL &&
            strcmp(member->character.id, id) == 0) {
            continue;
        }

        for (size_t j = 0U; j < character_count; ++j) {
            const mano_play_character_t *c = &characters[j];

            if (c->id == NULL || strcmp(c->id, id) != 0) {
                continue;
            }

            mano_character_t temp = {0};
            temp.id = mano_replay_copy_cstr(c->id);
            temp.name = mano_replay_copy_cstr(c->name);
            memcpy(temp.color, c->color, 3U);
            temp.gender = c->gender;
            temp.humanoid = c->humanoid;
            temp.speech_language = c->speech_language;
            temp.voice = mano_replay_copy_cstr(c->voice);
            temp.fish_audio_voice = mano_replay_copy_cstr(c->fish_audio_voice);

            for (size_t k = 0U; k < c->expressions.count; ++k) {
                const mano_expression_t *e = &c->expressions.items[k];
                const char *name = e->name != NULL ? e->name : "";
                const char *sprite = e->sprite != NULL ? e->sprite : "";

                mano_expression_t *added = mano_character_expression_add(
                    &temp, name, strlen(name), sprite, strlen(sprite));

                if (added != NULL) {
                    added->non_humanoid = e->non_humanoid;
                }
            }

            for (size_t k = 0U; k < c->terms.count; ++k) {
                mano_story_term_t *term = mano_character_term_add(&temp);

                if (term != NULL) {
                    term->source =
                        mano_replay_copy_cstr(c->terms.items[k].source);

                    term->target =
                        mano_replay_copy_cstr(c->terms.items[k].target);
                }
            }

            for (size_t k = 0U; k < c->presets.count; ++k) {
                mano_preset_t *preset = mano_character_preset_add(&temp);

                if (preset != NULL) {
                    preset->name =
                        mano_replay_copy_cstr(c->presets.items[k].name);

                    preset->text =
                        mano_replay_copy_cstr(c->presets.items[k].text);

                    preset->voice =
                        mano_replay_copy_cstr(c->presets.items[k].voice);
                }
            }

            char *voice_rel = mano_replay_copy_cstr(c->voice_rel);
            mano_replay_play_character_destroy(&member->character);
            member->character = (mano_play_character_t){0};
            member->character.id = temp.id;
            member->character.name = temp.name;
            memcpy(member->character.color, temp.color, 3U);
            member->character.gender = temp.gender;
            member->character.humanoid = temp.humanoid;
            member->character.speech_language = temp.speech_language;
            member->character.expressions = temp.expressions;
            member->character.terms = temp.terms;
            member->character.presets = temp.presets;
            member->character.voice = temp.voice;
            member->character.fish_audio_voice = temp.fish_audio_voice;
            member->character.voice_rel = voice_rel;
            member->character.loaded = true;
            break;
        }
    }
}

static void
mano_replay_wire_room_state(mano_message_room_state_t *wire,
                            const mano_recording_room_event_t *value) {
    memset(wire, 0, sizeof(*wire));
    memcpy(wire->room_name, value->room_name, sizeof(wire->room_name));
    memcpy(wire->map_id, value->map_id, sizeof(wire->map_id));
    memcpy(wire->map_name, value->map_name, sizeof(wire->map_name));
    wire->capacity = value->capacity;
    wire->count = value->count;
    wire->voice_synthesis = value->voice_synthesis;
    wire->voice_translation = value->voice_translation;
    wire->voice_online = value->voice_online;
    wire->mt_online = value->mt_online;
    wire->voice_fish = value->voice_fish;
    wire->voice_tone = value->voice_tone;

    for (size_t i = 0U; i < value->count && i < MANO_MAX_PLAYERS &&
                        i < MANO_RECORDING_MAX_PLAYERS;
         ++i) {
        const mano_recording_message_player_t *p = &value->players[i];
        mano_message_player_t *d = &wire->players[i];
        d->id = p->id;
        d->resource_owner = p->resource_owner;
        d->stand = p->stand;
        d->expression = p->expression;
        d->scene = p->scene;
        d->ping = p->ping;
        d->in_game = p->in_game;
        d->joined = p->joined;
        d->synced = p->synced;
        memcpy(d->nickname, p->nickname, sizeof(d->nickname));
        memcpy(d->character_id, p->character_id, sizeof(d->character_id));
        memcpy(d->character_name, p->character_name, sizeof(d->character_name));
        memcpy(d->color, p->color, 3U);
        d->virtual_role = p->virtual_role;
        d->observer = p->observer;
        d->bot = p->bot;
    }
}

static void
mano_replay_item_action_event(mano_item_action_event_t *out,
                              const mano_recording_item_event_t *value) {
    memset(out, 0, sizeof(*out));
    out->kind = (mano_item_action_kind_t)value->kind;
    out->view = (mano_item_action_view_t)value->view;
    out->actor = value->actor;
    out->item = value->item;
    out->target = value->target;
    out->scene = value->scene;
    out->found = value->found != 0U;
    out->has_image = value->has_image != 0U;

    memcpy(out->image_hash.bytes, value->image_hash,
           sizeof(out->image_hash.bytes));

    out->image_size = value->image_size;
    out->item_name = mano_replay_copy_cstr(value->item_name);
    out->item_description = mano_replay_copy_cstr(value->item_description);
    out->actor_name = mano_replay_copy_cstr(value->actor_name);
    out->actor_nickname = mano_replay_copy_cstr(value->actor_nickname);
    out->target_name = mano_replay_copy_cstr(value->target_name);
}

static void
mano_replay_script_line(mano_play_script_line_t *out, const char *directory,
                        const mano_recording_script_line_event_t *value) {
    memset(out, 0, sizeof(*out));
    out->background = mano_replay_resolve_asset(directory, value->background);
    out->name = mano_replay_copy_cstr(value->name);
    memcpy(out->color, value->color, 3U);
    out->text = mano_replay_copy_cstr(value->text);
    out->line = value->line;
    out->total_lines = value->total_lines;
    out->utterance = value->utterance;
    out->voiced = value->voiced;
    out->preset_voiced = value->preset_voiced;
    out->echo = value->echo;

    if (value->actors.count > 0U &&
        mano_replay_list_reserve((void **)&out->actors.items,
                                 &out->actors.capacity, value->actors.count,
                                 sizeof(*out->actors.items))) {
        for (size_t i = 0U; i < value->actors.count; ++i) {
            const mano_recording_script_actor_event_t *a =
                &value->actors.items[i];

            mano_play_script_actor_t *d =
                &out->actors.items[out->actors.count++];

            memset(d, 0, sizeof(*d));
            d->sprite = mano_replay_resolve_asset(directory, a->sprite);
            d->position = a->position;
            d->humanoid = a->humanoid;
        }
    }
}

void mano_replay_state_apply_event(mano_play_room_t *target,
                                   const mano_recording_event_t *value,
                                   const mano_replay_source_t *source,
                                   mano_replay_cursor_t *cursor) {
    switch (value->kind) {
    case MANO_EVENT_KIND_ROOM: {
        mano_message_room_state_t wire = {0};
        mano_replay_wire_room_state(&wire, &value->room);
        mano_play_player_list_t removed = {0};
        (void)mano_play_room_apply_room_state(target, &wire, true, &removed);
        mano_play_player_list_destroy(&removed);
        target->self_id = 0U;
        target->observer = true;

        mano_replay_state_attach_characters(target, source->characters,
                                            source->character_count);

        break;
    }

    case MANO_EVENT_KIND_CHAT: {
        uint32_t generation = target->dialog_generation;

        if (value->chat.speaker == 0U) {
            (void)mano_play_room_handle_broadcast(target, value->chat.text,
                                                  strlen(value->chat.text));
        } else {
            (void)mano_play_room_handle_chat(
                target, value->chat.speaker, value->chat.text,
                strlen(value->chat.text), value->chat.utterance,
                value->chat.preset_voiced);
        }

        if (target->dialog_generation != generation) {
            cursor->dialog_time_ms = value->time_ms;
        }

        break;
    }
    case MANO_EVENT_KIND_MUSIC:
        target->global_music_index = value->music.index;
        break;
    case MANO_EVENT_KIND_SCRIPT_STATE:
        (void)mano_play_room_apply_script_state(
            target, value->script_state.active, value->script_state.name,
            strlen(value->script_state.name), value->script_state.total_lines);

        break;

    case MANO_EVENT_KIND_SCRIPT_LINE: {
        mano_play_script_line_t staged = {0};

        mano_replay_script_line(&staged, source->directory,
                                &value->script_line);

        (void)mano_play_room_apply_script_line(target, &staged);

        for (size_t i = 0U; i < staged.actors.count; ++i) {
            free(staged.actors.items[i].sprite);
        }

        free(staged.actors.items);
        free(staged.background);
        free(staged.name);
        free(staged.text);
        cursor->dialog_time_ms = value->time_ms;
        break;
    }

    case MANO_EVENT_KIND_ITEM: {
        uint32_t generation = target->dialog_generation;
        mano_item_action_event_t action = {0};
        mano_replay_item_action_event(&action, &value->item);
        (void)mano_play_room_handle_item_event(target, &action);
        mano_item_action_event_destroy(&action);

        if (target->dialog_generation != generation) {
            cursor->dialog_time_ms = value->time_ms;
        }

        break;
    }

    case MANO_EVENT_KIND_VOICE_STATUS: {
        uint32_t phase = value->status.phase;

        if (phase > (uint32_t)MANO_VOICE_STATUS_SYNTHESIZING) {
            phase = (uint32_t)MANO_VOICE_STATUS_SYNTHESIZING;
        }

        target->voice_status.speaker = value->status.speaker;
        target->voice_status.has_scene = value->status.has_scene;
        target->voice_status.scene = value->status.scene;
        target->voice_status.phase = (mano_voice_status_phase_t)phase;
        break;
    }
    case MANO_EVENT_KIND_VOICE:
    case MANO_EVENT_KIND_UNKNOWN:
        break;
    }
}

void mano_replay_state_apply_events_up_to(const mano_play_room_t *target,
                                          const mano_replay_source_t *source,
                                          uint64_t time_ms,
                                          mano_replay_cursor_t *cursor) {
    if (cursor->next_event > source->event_count) {
        cursor->next_event = source->event_count;
    }

    while (cursor->next_event < source->event_count &&
           source->events[cursor->next_event].time_ms <= time_ms) {
        size_t index = cursor->next_event;

        mano_replay_state_apply_event(target, &source->events[index], source,
                                      cursor);

        cursor->next_event = index + 1U;
    }
}

void mano_replay_state_derive_room(mano_play_room_t *target,
                                   const mano_replay_source_t *source,
                                   bool has_camera_scene, int camera_scene,
                                   bool voice_synthesis,
                                   const mano_replay_position_t *position,
                                   mano_replay_cursor_t *cursor) {
    mano_replay_state_base_room(target, source,
                                position->history_revision_seed);

    *cursor = (mano_replay_cursor_t){0};

    if (has_camera_scene && camera_scene >= 0 &&
        (size_t)camera_scene < source->map.scenes.count) {
        target->has_listener_scene = true;
        target->listener_scene = camera_scene;
    }

    target->voice_synthesis = voice_synthesis;

    mano_replay_state_apply_events_up_to(target, source, position->time_ms,
                                         cursor);

    for (size_t i = 0U; i < target->notices.count; ++i) {
        free(target->notices.items[i].text);
    }

    target->notices.count = 0U;
}

uint32_t mano_replay_state_music_index_at(const mano_replay_source_t *source,
                                          uint64_t time_ms) {
    uint32_t index = MANO_REPLAY_NO_MUSIC_INDEX;

    for (size_t i = 0U; i < source->event_count; ++i) {
        if (source->events[i].time_ms > time_ms) {
            break;
        }

        if (source->events[i].kind == MANO_EVENT_KIND_MUSIC) {
            index = source->events[i].music.index;
        }
    }

    return index;
}

size_t *mano_replay_state_voices_at(const mano_recording_event_t *events,
                                    size_t count, uint64_t time_ms,
                                    size_t *out_count) {
    size_t *result = NULL;
    size_t found = 0U;

    for (size_t i = 0U; i < count; ++i) {
        const mano_recording_event_t *event = &events[i];

        if (event->kind != MANO_EVENT_KIND_VOICE ||
            time_ms < event->voice.start_ms ||
            time_ms - event->voice.start_ms >= event->voice.duration_ms) {
            continue;
        }

        size_t *next = realloc(result, (found + 1U) * sizeof(*result));

        if (next == NULL) {
            break;
        }

        result = next;
        result[found++] = i;
    }

    *out_count = found;
    return result;
}

uint64_t mano_replay_state_seek_time_ms(const mano_seek_target_t *target) {
    if (!(target->seconds > 0.0)) {
        return 0U;
    }

    double duration = (double)target->duration_ms / 1000.0;

    if (target->seconds >= duration) {
        return target->duration_ms;
    }

    return (uint64_t)(target->seconds * 1000.0);
}

mano_clip_t *mano_replay_state_trim_voice(const mano_clip_t *clip,
                                          uint64_t from_ms) {
    if (clip == NULL) {
        return NULL;
    }

    int rate = mano_clip_sample_rate(clip);
    size_t count = mano_clip_sample_count(clip);

    if (from_ms == 0U || rate <= 0) {
        const float *all = mano_clip_const_samples(clip);
        mano_clip_t *copy = NULL;

        if (all != NULL &&
            mano_clip_create_copy(all, count, rate, &copy) == MANO_OK) {
            return copy;
        }

        return NULL;
    }

    uint64_t r = (uint64_t)rate;
    uint64_t frames = (from_ms / 1000U) * r + (from_ms % 1000U) * r / 1000U;

    if (frames >= count) {
        return NULL;
    }

    const float *samples = mano_clip_const_samples(clip);

    if (samples == NULL) {
        return NULL;
    }

    mano_clip_t *result = NULL;

    if (mano_clip_create_copy(samples + frames, count - (size_t)frames, rate,
                              &result) != MANO_OK) {
        return NULL;
    }

    return result;
}
