#include "manotete/game/net/server_bots_speech.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_voice_wait_queue.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_status.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_play.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"
#include "manotete/game/net/trigger_jitter_source.h"
#include "manotete/game/play/voice_rules.h"

static mano_server_bot_list_t *bots_of(const mano_server_data_t *data) {
    if (data == NULL || data->bots == NULL) {
        return NULL;
    }

    return mano_server_bots_private_list((mano_server_bots_t *)data->bots);
}

static char *format_text(const char *format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    const int needed = vsnprintf(NULL, 0U, format, copy);
    va_end(copy);

    if (needed < 0) {
        va_end(args);
        return NULL;
    }

    char *out = malloc((size_t)needed + 1U);

    if (out != NULL) {
        vsnprintf(out, (size_t)needed + 1U, format, args);
    }

    va_end(args);
    return out;
}

bool mano_bot_scenes_audible(const mano_map_t *map, int32_t from, int32_t to) {
    if (map == NULL || from < 0 || to < 0 ||
        (size_t)from >= map->scenes.count || (size_t)to >= map->scenes.count) {
        return false;
    }

    if (from == to) {
        return true;
    }

    const mano_scene_t *source = &map->scenes.items[(size_t)from];
    const mano_scene_t *listener = &map->scenes.items[(size_t)to];

    const mano_voice_listener_t at_listener = {
        .position = {listener->position[0], listener->position[1],
                     listener->position[2]},
        .yaw = 0.0F,
    };

    const mano_voice_gains_t gains =
        mano_play_compute_voice_gains(source->position, &at_listener, 1.0F);

    return gains.left > 0.0F || gains.right > 0.0F;
}

bool mano_bot_utterance_perceived(const mano_server_bot_t *bot,
                                  uint32_t utterance, int32_t scene, float x,
                                  float y, float z) {
    (void)x;
    (void)y;
    (void)z;

    if (bot == NULL || utterance == 0U) {
        return false;
    }

    for (size_t index = 0U; index < bot->voice_wait_count; ++index) {
        const mano_bot_voice_wait_t *wait =
            &bot->voice_waits[(bot->voice_wait_head + index) %
                              MANO_BOT_VOICE_WAIT_LIMIT];

        if (wait->utterance == utterance &&
            (!wait->has_scene || wait->scene == scene)) {
            return false;
        }
    }

    return true;
}

bool mano_bot_speech_synthesized(const mano_server_bot_t *bot,
                                 const mano_server_data_t *data) {
    if (bot == NULL || data == NULL || !data->voice_synthesis) {
        return false;
    }

    return data->voice_online || data->voice_fish ||
           bot->character.voice != NULL;
}

void mano_bot_resolve_voice_waits(mano_server_bot_t *bot,
                                  const mano_server_data_t *data) {
    if (bot == NULL || data == NULL || bot->voice_wait_count == 0U) {
        return;
    }

    uint64_t latest = bot->voice_wait_after_ticks;
    size_t kept = 0U;

    for (size_t index = 0U; index < bot->voice_wait_count; ++index) {
        const mano_bot_voice_wait_t wait =
            *mano_bot_voice_wait_slot(bot, index);

        uint64_t finished_at = 0U;

        if (!mano_server_voice_stream_finished_at(data, wait.utterance,
                                                  &finished_at)) {
            *mano_bot_voice_wait_slot(bot, kept++) = wait;
            continue;
        }

        if (wait.has_scene && wait.scene >= 0 &&
            (uint32_t)wait.scene < MANO_MAX_SCENES &&
            data->cooldown_until[wait.scene] > latest) {
            latest = data->cooldown_until[wait.scene];
        }

        if (finished_at > latest) {
            latest = finished_at;
        }
    }

    bot->voice_wait_count = kept;

    if (kept != 0U) {
        bot->voice_wait_after_ticks = latest;
        return;
    }

    if (latest != 0ULL) {
        mano_bot_voice_schedule_call(bot,
                                     latest + mano_trigger_jitter_draw(bot));

        bot->next_call_ticks =
            bot->next_call_ticks > latest ? bot->next_call_ticks : latest;
    }

    bot->voice_wait_after_ticks = 0ULL;
}

static void push_entry(mano_server_state_t *state, mano_server_bot_t *bot,
                       uint8_t kind, const char *speaker, const char *text,
                       size_t text_size) {
    mano_server_bot_push_entry(state, bot, kind, speaker,
                               speaker != NULL ? strlen(speaker) : 0U, text,
                               text_size);
}

void mano_bot_hear_chat(mano_server_state_t *state,
                        const mano_chat_source_t *source,
                        const char *speaker_name, size_t speaker_name_size,
                        const char *text, size_t text_size,
                        uint32_t utterance) {
    if (state == NULL || source == NULL || text == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || data->room == NULL || !source->has_scene ||
        source->scene < 0 || (uint32_t)source->scene >= MANO_MAX_SCENES) {
        return;
    }

    const uint64_t cooldown_end = data->cooldown_until[source->scene];
    (void)speaker_name_size;
    mano_server_bot_list_t *bots = bots_of(data);
    mano_server_bot_t *speaker = NULL;
    mano_server_bot_t *first_in_scene = NULL;

    for (size_t index = 0U; bots != NULL && index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (bot->player_id == source->speaker_id) {
            speaker = bot;
            continue;
        }

        if (!mano_bot_in_room(bot->status) ||
            bot->info.scene != source->scene) {
            continue;
        }

        push_entry(state, bot, MANO_BOT_ENTRY_KIND_HEARD, speaker_name, text,
                   text_size);

        if (bot->call_running) {
            continue;
        }

        if (bot->info.scene == source->scene) {
            if (first_in_scene == NULL ||
                bot->player_id < first_in_scene->player_id) {
                first_in_scene = bot;
            }

            continue;
        }

        const mano_bot_voice_wait_t wait = {utterance, true, source->scene};
        mano_bot_voice_wait_push(bot, &wait, cooldown_end);
    }

    if (first_in_scene != NULL) {
        const mano_bot_voice_wait_t wait = {utterance, true, source->scene};
        mano_bot_voice_wait_push(first_in_scene, &wait, cooldown_end);
    }

    if (speaker != NULL && !speaker->call_running) {
        const mano_bot_voice_wait_t wait = {utterance, true, source->scene};
        mano_bot_voice_wait_push(speaker, &wait, cooldown_end);
    }
}

void mano_bot_hear_broadcast(mano_server_state_t *state, const char *text,
                             size_t text_size) {
    if (state == NULL || text == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_bot_list_t *bots = bots_of(data);

    if (data == NULL || bots == NULL) {
        return;
    }

    char *heard =
        format_text("Administration broadcast: %.*s", (int)text_size, text);

    if (heard == NULL) {
        return;
    }

    const uint64_t trigger_at = mano_net_ticks() +
                                MANO_SERVER_CHAT_COOLDOWN_MS +
                                mano_trigger_jitter_draw(state);

    mano_server_bot_t *first[MANO_MAX_SCENES] = {0};

    for (size_t index = 0U; index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (!mano_bot_in_room(bot->status)) {
            continue;
        }

        push_entry(state, bot, MANO_BOT_ENTRY_KIND_OBSERVED, "", heard,
                   strlen(heard));

        if (bot->call_running || bot->info.scene < 0 ||
            (uint32_t)bot->info.scene >= MANO_MAX_SCENES) {
            continue;
        }

        mano_server_bot_t *chosen = first[bot->info.scene];

        if (chosen == NULL || bot->player_id < chosen->player_id) {
            first[bot->info.scene] = bot;
        }
    }

    for (uint32_t scene = 0U; scene < MANO_MAX_SCENES; ++scene) {
        if (first[scene] == NULL) {
            continue;
        }

        if (first[scene]->next_call_ticks == 0ULL ||
            trigger_at < first[scene]->next_call_ticks) {
            first[scene]->next_call_ticks = trigger_at;
        }
    }

    free(heard);
}

void mano_bot_hear_script_line(mano_server_state_t *state, const char *name,
                               size_t name_size, const char *text,
                               size_t text_size) {
    if (state == NULL || text == NULL || text_size == 0U) {
        return;
    }

    mano_server_bot_list_t *bots = bots_of(mano_server_state_data(state));
    char *speaker = mano_net_str_dup(name, name_size);

    for (size_t index = 0U; bots != NULL && index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (mano_bot_in_room(bot->status)) {
            push_entry(state, bot, MANO_BOT_ENTRY_KIND_HEARD,
                       speaker != NULL ? speaker : "", text, text_size);
        }
    }

    free(speaker);
}

void mano_bot_observe_move(mano_server_state_t *state, uint32_t mover_id,
                           const char *mover_name, size_t mover_name_size,
                           int32_t from_scene, int32_t to_scene) {
    if (state == NULL || mover_name == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || data->room == NULL || to_scene < 0 ||
        (size_t)to_scene >= data->room->map.scenes.count) {
        return;
    }

    const char *destination =
        data->room->map.scenes.items[(size_t)to_scene].name;

    char *speaker = mano_net_str_dup(mover_name, mover_name_size);

    if (speaker == NULL) {
        return;
    }

    char *observed = format_text("%s moved to %s.", speaker,
                                 destination != NULL ? destination : "");

    if (observed == NULL) {
        free(speaker);
        return;
    }

    mano_server_bot_list_t *bots = bots_of(data);

    for (size_t index = 0U; bots != NULL && index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (!mano_bot_in_room(bot->status) || bot->player_id == mover_id ||
            (bot->info.scene != from_scene && bot->info.scene != to_scene)) {
            continue;
        }

        push_entry(state, bot, MANO_BOT_ENTRY_KIND_OBSERVED, speaker, observed,
                   strlen(observed));
    }

    free(observed);
    free(speaker);
}

static void observe_presence(mano_server_state_t *state, const char *name,
                             size_t name_size, uint32_t exclude_id,
                             const char *verb) {
    if (state == NULL || name == NULL) {
        return;
    }

    char *speaker = mano_net_str_dup(name, name_size);

    if (speaker == NULL) {
        return;
    }

    char *observed = format_text("%s %s the room.", speaker, verb);

    if (observed == NULL) {
        free(speaker);
        return;
    }

    mano_server_bot_list_t *bots = bots_of(mano_server_state_data(state));

    for (size_t index = 0U; bots != NULL && index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (mano_bot_in_room(bot->status) && bot->player_id != exclude_id) {
            push_entry(state, bot, MANO_BOT_ENTRY_KIND_OBSERVED, "", observed,
                       strlen(observed));
        }
    }

    free(observed);
    free(speaker);
}

void mano_bot_observe_join(mano_server_state_t *state, const char *name,
                           size_t name_size, uint32_t exclude_id) {
    observe_presence(state, name, name_size, exclude_id, "joined");
}

void mano_bot_observe_leave(mano_server_state_t *state, const char *name,
                            size_t name_size, uint32_t exclude_id) {
    observe_presence(state, name, name_size, exclude_id, "left");
}

static bool scene_adjacent(const mano_play_map_t *map, int32_t from,
                           int32_t to) {
    if (map == NULL || from < 0 || to < 0 ||
        (size_t)from >= map->scenes.count || (size_t)to >= map->scenes.count) {
        return false;
    }

    const mano_scene_index_list_t *adjacent = &map->scenes.items[from].adjacent;

    for (size_t index = 0U; index < adjacent->count; ++index) {
        if (adjacent->items[index] == to) {
            return true;
        }
    }

    return false;
}

static void mirror_role(mano_server_data_t *data,
                        const mano_server_bot_t *bot) {
    if (data == NULL || !bot->has_role_index ||
        bot->role_index >= data->roles.count) {
        return;
    }

    mano_server_role_t *role = &data->roles.items[bot->role_index];

    if (role->holder == bot->player_id) {
        role->info.scene = bot->info.scene;
        role->info.expression = bot->info.expression;
        role->info.stand = bot->info.stand;
    }
}

void mano_bot_move(mano_server_bots_t *controller, mano_server_bot_t *bot,
                   int32_t scene) {
    mano_server_data_t *data = mano_server_bots_private_data(controller);
    mano_server_state_t *state = mano_server_bots_private_state(controller);

    if (data == NULL || bot == NULL || !mano_bot_in_room(bot->status) ||
        data->room == NULL || scene < 0 ||
        (size_t)scene >= data->room->map.scenes.count ||
        scene == bot->info.scene ||
        !scene_adjacent(&data->room->map, bot->info.scene, scene)) {
        return;
    }

    const int32_t from = bot->info.scene;
    bot->info.scene = scene;
    bot->info.stand = 0U;
    mirror_role(data, bot);

    if (state != NULL) {
        (void)mano_server_play_sync_room(state);
        mano_server_broadcast_room(state);

        mano_bot_observe_move(
            state, bot->player_id, bot->character_name,
            bot->character_name != NULL ? strlen(bot->character_name) : 0U,
            from, scene);
    }
}

void mano_bot_set_expression(mano_server_bots_t *controller,
                             mano_server_bot_t *bot, uint32_t index) {
    if (controller == NULL || bot == NULL || !mano_bot_in_room(bot->status) ||
        index >= bot->expressions_count) {
        return;
    }

    bot->info.expression = index;
    mirror_role(mano_server_bots_private_data(controller), bot);

    mano_server_state_t *state = mano_server_bots_private_state(controller);

    if (state != NULL) {
        (void)mano_server_play_sync_room(state);
        mano_server_broadcast_room(state);
    }
}

static const char *preset_text_of(const mano_server_bot_t *bot, bool has_preset,
                                  size_t preset_index) {
    if (!has_preset) {
        return NULL;
    }

    if (preset_index < bot->parsed.presets.count) {
        return bot->parsed.presets.items[preset_index].text;
    }

    if (preset_index < bot->character.presets.count) {
        return bot->character.presets.items[preset_index].text;
    }

    return NULL;
}

static bool bot_perceived(const mano_server_data_t *data,
                          const mano_server_bot_t *bot) {
    mano_bot_presence_list_t presences =
        mano_bot_presences(&data->peers, bots_of(data));

    bool perceived = false;

    for (size_t index = 0U; index < presences.count && !perceived; ++index) {
        const mano_bot_presence_t *presence = &presences.items[index];

        if (!presence->perceives || presence->id == bot->player_id) {
            continue;
        }

        if (presence->has_scene && presence->scene == bot->info.scene) {
            perceived = true;
        }
    }

    mano_bot_presence_list_destroy(&presences);
    return perceived;
}

char *mano_bot_speakable_text(const char *wanted, size_t wanted_size,
                              const mano_server_bot_t *bot) {
    if (!mano_bot_text_valid_utf8(wanted, wanted_size)) {
        const size_t preview = mano_bot_utf8_prefix(wanted, wanted_size, 120U);
        char *cut = mano_net_str_dup(wanted, preview);

        mano_log_message_args(
            MANO_LOG_LEVEL_WARNING, "logBotsSpeechInvalidUtf8",
            bot->character_name != NULL ? bot->character_name : "",
            cut != NULL ? cut : "");

        free(cut);
        return NULL;
    }

    const size_t spoken = mano_bot_spoken_text(wanted, wanted_size);

    if (spoken == 0U) {
        return NULL;
    }

    return mano_net_str_dup(wanted, spoken);
}

mano_bot_speak_outcome_t mano_bot_speak(mano_server_bots_t *controller,
                                        mano_server_bot_t *bot,
                                        const char *text, size_t text_size,
                                        uint32_t *published, bool has_preset,
                                        size_t preset_index) {
    mano_server_data_t *data = mano_server_bots_private_data(controller);
    mano_server_state_t *state = mano_server_bots_private_state(controller);

    (void)text_size;

    if (data == NULL || bot == NULL || !mano_bot_in_room(bot->status) ||
        bot->info.scene < 0 || (uint32_t)bot->info.scene >= MANO_MAX_SCENES) {
        return MANO_BOT_SPEAK_BLOCKED;
    }

    const char *wanted = preset_text_of(bot, has_preset, preset_index);

    if (wanted == NULL) {
        wanted = text;
    }

    if (wanted == NULL) {
        return MANO_BOT_SPEAK_BLOCKED;
    }

    char *spoken = mano_bot_speakable_text(wanted, strlen(wanted), bot);

    if (spoken == NULL) {
        return MANO_BOT_SPEAK_BLOCKED;
    }

    if (!bot_perceived(data, bot)) {
        if (state != NULL) {
            mano_server_bot_push_entry(state, bot, MANO_BOT_ENTRY_KIND_NOTICE,
                                       "", 0U, "botsNoticeNobody",
                                       strlen("botsNoticeNobody"));
        }

        free(spoken);
        return MANO_BOT_SPEAK_NOT_PERCEIVED;
    }

    const uint64_t now = mano_net_ticks();

    if (data->cooldown_until[bot->info.scene] > now) {
        free(spoken);
        return MANO_BOT_SPEAK_COOLDOWN;
    }

    const size_t spoken_size = strlen(spoken);

    if (mano_moderation_review_chat(spoken, spoken_size).blocked) {
        free(spoken);
        return MANO_BOT_SPEAK_BLOCKED;
    }

    data->cooldown_until[bot->info.scene] = now + MANO_SERVER_CHAT_COOLDOWN_MS;

    mano_message_chat_t message;
    memset(&message, 0, sizeof(message));
    message.speaker = bot->player_id;
    message.tone = bot->tone;
    message.preset = has_preset ? (uint8_t)(preset_index + 1U) : 0U;

    // A preset carrying a resolved recording plays its file from the reserved
    // utterance range; other speech synthesizes when the room allows it.
    uint32_t utterance = 0U;

    if (state != NULL) {
        const mano_preset_t *preset = NULL;

        if (has_preset && preset_index < bot->character.presets.count) {
            preset = &bot->character.presets.items[preset_index];
        }

        if (preset != NULL && preset->voice != NULL &&
            preset->voice[0] != '\0') {
            utterance = mano_server_next_preset_utterance(state);
            mano_server_start_preset_voice(
                state, bot->player_id, bot->info.scene >= 0, bot->info.scene,
                utterance, preset->voice);
        } else if (data->voice_synthesis) {
            utterance =
                mano_server_synthesize(state, bot->player_id, bot->info.scene,
                                       spoken, spoken_size, bot->tone);
        }

        message.utterance = utterance;
    }

    memcpy(message.text, spoken,
           spoken_size < MANO_NET_CHAT_CAPACITY ? spoken_size
                                                : MANO_NET_CHAT_CAPACITY - 1U);

    if (state != NULL) {
        (void)mano_server_state_send(state, 0U, MANO_MSG_CHAT, &message,
                                     sizeof(message), true);
    }

    if (bot->has_role_index && bot->role_index < data->roles.count) {
        mano_server_role_t *role = &data->roles.items[bot->role_index];

        if (role->holder == bot->player_id) {
            mano_server_history_line_t line;
            memset(&line, 0, sizeof(line));

            const char *name =
                bot->character_name != NULL ? bot->character_name : "";

            memcpy(line.name, name,
                   mano_text_length(name, sizeof(line.name) - 1U));

            memcpy(line.text, message.text,
                   mano_text_length(message.text, sizeof(line.text) - 1U));

            memcpy(line.color, bot->color, sizeof(line.color));
            line.bot = true;
            line.voiced = message.utterance != 0U;
            line.preset_voiced = message.preset != 0U;
            MANO_NET_LIST_PUSH(&role->history, line);

            while (role->history.count > MANO_SERVER_HISTORY_LIMIT) {
                MANO_NET_LIST_REMOVE_AT(&role->history, 0U);
            }
        }
    }

    if (state != NULL) {
        const mano_chat_source_t source = {bot->player_id, true,
                                           bot->info.scene};

        mano_bot_hear_chat(
            state, &source, bot->character_name,
            bot->character_name != NULL ? strlen(bot->character_name) : 0U,
            spoken, spoken_size, message.utterance);
    }

    if (published != NULL) {
        *published = message.utterance;
    }

    free(spoken);
    return MANO_BOT_SPEAK_DELIVERED;
}

void mano_bot_speech_update(mano_server_bots_t *controller,
                            mano_server_bot_t *bot) {
    if (controller == NULL || bot == NULL) {
        return;
    }

    mano_bot_resolve_voice_waits(bot,
                                 mano_server_bots_private_data(controller));

    if (!bot->pending_move) {
        return;
    }

    if (bot->pending_move_utterance != 0U) {
        uint64_t finished = 0U;

        if (!mano_server_voice_stream_finished_at(
                mano_server_bots_private_data(controller),
                bot->pending_move_utterance, &finished)) {
            return;
        }
    }

    bot->pending_move = false;
    bot->pending_move_utterance = 0U;
    mano_bot_move(controller, bot, bot->pending_move_scene);
}
