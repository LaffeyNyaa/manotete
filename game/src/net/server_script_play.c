#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/room.h"

#define MANO_SCRIPT_LINE_GAP_MS 700ULL
#define MANO_SCRIPT_LINE_MIN_MS 1400ULL
#define MANO_SCRIPT_LINE_MAX_MS 9000ULL
#define MANO_SCRIPT_LINE_BYTE_MS 45ULL

/// A text-only line reads for a byte-proportional span clamped to a human
/// pace, so a script without voices still reads at a natural rhythm.
static uint64_t script_line_duration_ms(const char *text) {
    const uint64_t estimate =
        (text != NULL ? strlen(text) : 0U) * MANO_SCRIPT_LINE_BYTE_MS;

    if (estimate < MANO_SCRIPT_LINE_MIN_MS) {
        return MANO_SCRIPT_LINE_MIN_MS;
    }

    return estimate < MANO_SCRIPT_LINE_MAX_MS ? estimate
                                              : MANO_SCRIPT_LINE_MAX_MS;
}

static const mano_session_context_t *
script_owner(const mano_server_data_t *data) {
    return data != NULL ? (const mano_session_context_t *)data->owner : NULL;
}

static const mano_store_t *script_store(const mano_server_data_t *data) {
    const mano_session_context_t *owner = script_owner(data);

    if (owner == NULL || owner->game == NULL) {
        return NULL;
    }

    return mano_game_data((const mano_game_t *)owner->game);
}

static const mano_script_document_t *
script_find_document(const mano_store_t *store, const char *script_id,
                     size_t id_size) {
    if (store == NULL || script_id == NULL) {
        return NULL;
    }

    const mano_script_list_t *scripts = mano_store_scripts(store);

    if (scripts == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < scripts->count; ++index) {
        const mano_script_document_t *candidate = &scripts->items[index];

        if (candidate->id != NULL &&
            mano_net_text_equal(candidate->id, strlen(candidate->id), script_id,
                                id_size)) {
            return candidate;
        }
    }

    return NULL;
}

/// Resolves the document's bound map; a host whose library lost the map still
/// plays the script from its captured snapshot, exactly like a client device.
static const mano_map_t *
script_bound_map(const mano_store_t *store,
                 const mano_script_document_t *script) {
    if (script == NULL) {
        return NULL;
    }

    if (store != NULL && script->map_id != NULL) {
        const mano_map_list_t *maps = mano_store_maps(store);

        if (maps != NULL) {
            for (size_t index = 0U; index < maps->count; ++index) {
                const mano_map_t *map = &maps->items[index];

                if (map->id != NULL &&
                    mano_net_text_equal(map->id, strlen(map->id),
                                        script->map_id,
                                        strlen(script->map_id))) {
                    return map;
                }
            }
        }
    }

    return script->snapshot.has_bound_map ? &script->snapshot.bound_map : NULL;
}

static const mano_character_t *
script_cast_find(const mano_character_list_t *cast, const char *id,
                 size_t id_size) {
    if (cast == NULL || id == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < cast->count; ++index) {
        const mano_character_t *character = &cast->items[index];

        if (character->id != NULL &&
            mano_net_text_equal(character->id, strlen(character->id), id,
                                id_size)) {
            return character;
        }
    }

    return NULL;
}

static char *script_dup_rel(const char *rel_prefix, const char *rel) {
    const size_t prefix_size = rel_prefix != NULL ? strlen(rel_prefix) : 0U;
    const size_t rel_size = rel != NULL ? strlen(rel) : 0U;

    char *joined = malloc(prefix_size + rel_size + 1U);

    if (joined == NULL) {
        return NULL;
    }

    if (prefix_size != 0U) {
        memcpy(joined, rel_prefix, prefix_size);
    }

    if (rel_size != 0U) {
        memcpy(joined + prefix_size, rel, rel_size);
    }

    joined[prefix_size + rel_size] = '\0';
    return joined;
}

/// Flattens one actor slot: an unknown cast member stages as nothing, while a
/// known one resolves its expression sprite under the room-relative prefix.
static bool script_flatten_actor(const mano_character_list_t *cast,
                                 const char *rel_prefix,
                                 const mano_script_actor_t *source,
                                 mano_server_script_actor_t *out) {
    memset(out, 0, sizeof(*out));

    if (source->character_id == NULL) {
        return false;
    }

    const mano_character_t *owner = script_cast_find(
        cast, source->character_id, strlen(source->character_id));

    if (owner == NULL) {
        return false;
    }

    int position = source->position;

    if (position < 0) {
        position = 0;
    } else if (position > 2) {
        position = 2;
    }

    out->position = (uint32_t)position;
    out->humanoid = owner->humanoid;

    for (size_t index = 0U; index < owner->expressions.count; ++index) {
        const mano_expression_t *expression = &owner->expressions.items[index];

        const bool name_match =
            expression->name != NULL && source->expression != NULL &&
            mano_net_text_equal(expression->name, strlen(expression->name),
                                source->expression, strlen(source->expression));

        const bool sprite_match =
            expression->sprite != NULL && source->expression != NULL &&
            mano_net_text_equal(expression->sprite, strlen(expression->sprite),
                                source->expression, strlen(source->expression));

        if (name_match || sprite_match) {
            out->sprite = script_dup_rel(rel_prefix, expression->sprite);
            out->humanoid = !expression->non_humanoid;
            break;
        }
    }

    return true;
}

/// Resolves the background of a bound map scene; an unbound entry shows none.
static char *script_scene_background(const mano_map_t *map, bool has_map_scene,
                                     int map_scene) {
    if (map == NULL || !has_map_scene || map_scene < 0 ||
        (size_t)map_scene >= map->scenes.count) {
        return NULL;
    }

    const char *image = map->scenes.items[map_scene].image;

    return image != NULL ? mano_net_str_dup(image, strlen(image)) : NULL;
}

/// Locates the playlist ordinal a script music id occupies on the bound map;
/// an unknown id or a script running on another map stages as no music.
static uint32_t script_music_slot(const mano_map_t *map, bool same_map,
                                  const char *music_id) {
    if (map == NULL || !same_map || music_id == NULL || music_id[0] == '\0') {
        return MANO_NO_MUSIC_INDEX;
    }

    for (size_t index = 0U; index < map->musics.count; ++index) {
        const mano_music_track_t *track = &map->musics.items[index];

        if (track->id != NULL &&
            mano_net_text_equal(track->id, strlen(track->id), music_id,
                                strlen(music_id))) {
            return (uint32_t)index;
        }
    }

    return MANO_NO_MUSIC_INDEX;
}

static bool script_flatten_lines(const mano_script_document_t *script,
                                 const mano_map_t *map,
                                 const mano_character_list_t *cast,
                                 mano_server_script_playback_t *playback) {
    // Host-library scripts read straight from the store's own paths; the
    // uploaded snapshot prefix joins here once upload extraction lands, both
    // shapes sharing this flattening.
    const char *rel_prefix = "";

    for (size_t index = 0U; index < script->scenes.count; ++index) {
        const mano_script_scene_entry_t *scene = &script->scenes.items[index];
        const bool same_map =
            map != NULL && script->map_id != NULL && map->id != NULL &&
            mano_net_text_equal(map->id, strlen(map->id), script->map_id,
                                strlen(script->map_id));

        for (size_t line_index = 0U; line_index < scene->lines.count;
             ++line_index) {
            const mano_script_line_t *line = &scene->lines.items[line_index];
            mano_server_script_line_t staged;
            memset(&staged, 0, sizeof(staged));

            staged.background = script_scene_background(
                map, scene->has_map_scene, scene->map_scene);

            // A bound scene's stored echo snapshot decides the line's indoor
            // reverb, not the live map or the listener's position.
            staged.echo = scene->indoor_echo;
            staged.music = script_music_slot(map, same_map, line->music_id);
            staged.tone = (uint8_t)line->tone;
            staged.has_speaker =
                line->speaker != NULL && line->speaker[0] != '\0';

            if (staged.has_speaker && cast->count != 0U) {
                const mano_character_t *speaker = script_cast_find(
                    cast, line->speaker, strlen(line->speaker));

                if (speaker != NULL) {
                    staged.speaker = (uint32_t)(speaker - cast->items);
                    memcpy(staged.color, speaker->color, sizeof(staged.color));
                }
            }

            staged.text = line->text != NULL
                              ? mano_net_str_dup(line->text, strlen(line->text))
                              : NULL;
            staged.speech = line->spoken_text != NULL
                                ? mano_net_str_dup(line->spoken_text,
                                                   strlen(line->spoken_text))
                                : NULL;
            staged.voice = line->voice != NULL
                               ? script_dup_rel(rel_prefix, line->voice)
                               : NULL;

            for (size_t actor_index = 0U; actor_index < line->actors.count &&
                                          actor_index < MANO_MAX_SCRIPT_ACTORS;
                 ++actor_index) {
                mano_server_script_actor_t actor;

                if (script_flatten_actor(cast, rel_prefix,
                                         &line->actors.items[actor_index],
                                         &actor)) {
                    MANO_NET_LIST_PUSH(&staged.actors, actor);
                }
            }

            MANO_NET_LIST_PUSH(&playback->lines, staged);
        }
    }

    return playback->lines.count != 0U;
}

/// Builds the speaking cast from the library and falls back to the snapshot's
/// captured characters, so a script keeps its voices on a device that never
/// imported the package.
static void script_resolve_cast(const mano_store_t *store,
                                const mano_script_document_t *script,
                                mano_character_list_t *cast) {
    const mano_character_list_t *library =
        store != NULL ? mano_store_characters(store) : NULL;

    const mano_character_list_t *sources[2] = {library,
                                               &script->snapshot.characters};

    for (size_t source_index = 0U; source_index < 2U; ++source_index) {
        const mano_character_list_t *source = sources[source_index];

        if (source == NULL) {
            continue;
        }

        for (size_t index = 0U; index < source->count; ++index) {
            const mano_character_t *character = &source->items[index];

            if (character->id == NULL ||
                script_cast_find(cast, character->id, strlen(character->id)) !=
                    NULL) {
                continue;
            }

            MANO_NET_LIST_PUSH(cast, *character);
        }
    }
}

void mano_server_script_play(mano_server_state_t *state, uint32_t peer_id,
                             const char *name, size_t name_size,
                             bool has_teleport_scene, int32_t teleport_scene) {
    if (state == NULL || name == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || !peer->admin) {
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_NOTADMIN, name, name_size);

        return;
    }

    if (mano_script_host_playback(state) != NULL) {
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_ALREADYPLAYING, name,
                                  name_size);

        return;
    }

    const mano_status_t status = mano_script_host_start(state, name, name_size);

    if (status != MANO_OK) {
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_NOTFOUND, name, name_size);

        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_script_playback_t *playback = &data->playback;

    const mano_store_t *store = script_store(data);

    // The host library keys its rows by the document id the room published,
    // so the stored name matches the document id directly.
    const mano_script_document_t *document = script_find_document(
        store, playback->name,
        playback->name != NULL ? strlen(playback->name) : 0U);

    if (document == NULL) {
        mano_script_host_stop(state);
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_NOTREADY, name, name_size);

        return;
    }

    mano_character_list_t cast;
    memset(&cast, 0, sizeof(cast));
    script_resolve_cast(store, document, &cast);

    const mano_map_t *map = script_bound_map(store, document);
    const bool flattened = script_flatten_lines(document, map, &cast, playback);

    free(cast.items);

    if (!flattened) {
        mano_script_host_stop(state);
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_NOTREADY, name, name_size);

        return;
    }

    const mano_session_context_t *owner = script_owner(data);

    if (owner != NULL && owner->room != NULL) {
        int32_t current = -1;

        if (mano_play_room_current_scene(owner->room, &current) &&
            current >= 0) {
            playback->voice_scene = (uint32_t)current;
        }
    }

    playback->voice_speaker = data->local_peer;
    playback->has_teleport_scene = has_teleport_scene;
    playback->teleport_scene = teleport_scene;
    playback->next_line_ticks = 0ULL;
    playback->utterance = 0U;
    playback->music = MANO_NO_MUSIC_INDEX;

    // The script's own music replaces the room's background for the whole
    // playback; the room's current track comes back when it ends.
    mano_server_music_pause_for_script(state);

    const mano_message_script_state_t state_msg =
        mano_server_script_state_message(state);

    (void)mano_server_state_send(state, 0U, MANO_MSG_SCRIPT_STATE, &state_msg,
                                 sizeof(state_msg), true);

    mano_server_script_playback_update(state);
}

void mano_server_script_stop(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    const mano_server_data_t *data = mano_server_state_data(state);
    const bool was_active = data->playback_active;
    const uint32_t resume = data->playback.resume_music;

    mano_script_host_stop(state);

    if (was_active) {
        const mano_message_script_state_t state_msg =
            mano_server_script_state_message(state);

        (void)mano_server_state_send(state, 0U, MANO_MSG_SCRIPT_STATE,
                                     &state_msg, sizeof(state_msg), true);

        mano_server_music_resume(state, resume);
    }
}

mano_message_script_state_t
mano_server_script_state_message(const mano_server_state_t *state) {
    mano_message_script_state_t message;
    memset(&message, 0, sizeof(message));

    if (state == NULL) {
        return message;
    }

    const mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)(uintptr_t)state);

    if (!data->playback_active) {
        return message;
    }

    message.active = 1U;
    message.total_lines = (uint32_t)data->playback.lines.count;

    if (data->playback.name != NULL) {
        memcpy(
            message.name, data->playback.name,
            mano_text_length(data->playback.name, sizeof(message.name) - 1U));
    }

    return message;
}

bool mano_server_script_line_message(const mano_server_state_t *state,
                                     mano_message_script_line_t *out) {
    if (state == NULL || out == NULL) {
        return false;
    }

    const mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)(uintptr_t)state);

    if (!data->playback_active ||
        data->playback.line >= data->playback.lines.count) {
        return false;
    }

    const mano_server_script_line_t *line =
        &data->playback.lines.items[data->playback.line];

    memset(out, 0, sizeof(*out));
    out->line = (uint32_t)data->playback.line;
    out->total_lines = (uint32_t)data->playback.lines.count;
    out->utterance = data->playback.utterance;
    out->music = line->music;

    out->scene =
        data->playback.has_teleport_scene ? data->playback.teleport_scene : -1;

    out->echo = line->echo ? 1U : 0U;
    out->voiced = line->voice != NULL ? 1U : 0U;
    out->preset_voiced = line->voice != NULL ? 1U : 0U;
    memcpy(out->color, line->color, sizeof(out->color));

    if (line->background != NULL) {
        memcpy(
            out->background, line->background,
            mano_text_length(line->background, sizeof(out->background) - 1U));
    }

    if (line->text != NULL) {
        memcpy(out->text, line->text,
               mano_text_length(line->text, sizeof(out->text) - 1U));
    }

    if (line->name != NULL) {
        memcpy(out->name, line->name,
               mano_text_length(line->name, sizeof(out->name) - 1U));
    }

    const size_t actor_count = line->actors.count < MANO_MAX_SCRIPT_ACTORS
                                   ? line->actors.count
                                   : MANO_MAX_SCRIPT_ACTORS;

    out->actor_count = (uint32_t)actor_count;

    for (size_t index = 0U; index < actor_count; ++index) {
        const mano_server_script_actor_t *actor = &line->actors.items[index];
        out->actors[index].position = actor->position;
        out->actors[index].humanoid = actor->humanoid ? 1U : 0U;

        if (actor->sprite != NULL) {
            memcpy(out->actors[index].sprite, actor->sprite,
                   mano_text_length(actor->sprite,
                                    sizeof(out->actors[index].sprite) - 1U));
        }
    }

    return true;
}

/// Resends the running playback to a peer that joined mid-script: the joiner
/// hears what is left of the line, a drained line arriving as text alone.
void mano_server_script_send_state(mano_server_state_t *state,
                                   uint32_t peer_id) {
    if (state == NULL || !mano_server_state_data(state)->playback_active) {
        return;
    }

    const mano_message_script_state_t state_msg =
        mano_server_script_state_message(state);

    (void)mano_server_state_send(state, peer_id, MANO_MSG_SCRIPT_STATE,
                                 &state_msg, sizeof(state_msg), true);

    mano_message_script_line_t joining;

    if (mano_server_script_line_message(state, &joining)) {
        joining.utterance = mano_server_state_data(state)->playback.utterance;
        joining.voiced = joining.utterance != 0U ? 1U : 0U;

        (void)mano_server_state_send(state, peer_id, MANO_MSG_SCRIPT_LINE,
                                     &joining, sizeof(joining), true);
    }
}

void mano_server_script_playback_update(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (!data->playback_active) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    /* A voiced line holds the room until its stream drained plus a gap, so
       the pacing follows the audio rather than a fixed interval. */
    if (data->playback.utterance != 0U) {
        uint64_t finished_at = 0ULL;

        if (!mano_server_voice_stream_finished_at(
                data, data->playback.utterance, &finished_at)) {
            return;
        }

        data->playback.utterance = 0U;
        data->playback.next_line_ticks = finished_at + MANO_SCRIPT_LINE_GAP_MS;
    }

    if (data->playback.next_line_ticks == 0ULL ||
        now < data->playback.next_line_ticks) {
        return;
    }

    if (data->playback.line >= data->playback.lines.count) {
        mano_server_script_stop(state);
        return;
    }

    mano_server_script_line_t *line =
        &data->playback.lines.items[data->playback.line];

    data->playback.utterance = 0U;

    if (line->music != data->playback.music) {
        data->playback.music = line->music;
        data->global_music_index = line->music;
        mano_server_music_publish(state);
    }

    mano_message_script_line_t message;

    if (mano_server_script_line_message(state, &message)) {
        // A recorded line plays its file from the reserved utterance range; a
        // spoken line without one synthesizes through the room's speech stage
        // when the room allows synthesis at all.
        if (line->voice != NULL) {
            data->playback.utterance =
                MANO_SCRIPT_UTTERANCE_BASE +
                (uint32_t)(data->playback.line & 0x3FFFFFFFU);
            message.utterance = data->playback.utterance;
            message.voiced = 1U;
            message.preset_voiced = 1U;

            // The staged relative path resolves against the store's user
            // directory; without a store the file is unreachable, so the
            // stream metadata alone still tells clients the room is waiting.
            const mano_store_t *store = script_store(data);
            mano_text_result_t path = {MANO_ERR_INVALID, NULL};

            if (store != NULL) {
                path = mano_store_path(store, line->voice, strlen(line->voice));
            }

            mano_server_voice_stream_publish(
                state, data->playback.utterance, data->playback.voice_speaker,
                true, (int32_t)data->playback.voice_scene, 0U, 0U, false);

            if (path.status == MANO_OK && path.text != NULL) {
                mano_server_start_preset_voice(
                    state, data->playback.voice_speaker, true,
                    (int32_t)data->playback.voice_scene,
                    data->playback.utterance, path.text);
                free(path.text);
            }
        } else if (data->voice_synthesis) {
            const char *speech = line->speech != NULL && line->speech[0] != '\0'
                                     ? line->speech
                                     : line->text;

            if (speech != NULL) {
                data->playback.utterance =
                    mano_server_synthesize(state, data->playback.voice_speaker,
                                           (int32_t)data->playback.voice_scene,
                                           speech, strlen(speech), line->tone);
            }

            message.utterance = data->playback.utterance;
            message.voiced = data->playback.utterance != 0U ? 1U : 0U;
            message.preset_voiced = 0U;
        } else {
            message.utterance = 0U;
            message.voiced = 0U;
            message.preset_voiced = 0U;
        }

        (void)mano_server_state_send(state, 0U, MANO_MSG_SCRIPT_LINE, &message,
                                     sizeof(message), true);

        const char *name =
            mano_wire_text(message.name, sizeof(message.name), NULL);
        const char *text =
            mano_wire_text(message.text, sizeof(message.text), NULL);

        mano_bot_hear_script_line(state, name, strlen(name), text,
                                  strlen(text));

        // Only an unvoiced line paces itself by the text estimate; a voiced
        // one waits for the stream's drained tick instead.
        if (data->playback.utterance == 0U) {
            data->playback.next_line_ticks =
                now + script_line_duration_ms(line->text);
        }

        ++data->playback.line;
    }
}
