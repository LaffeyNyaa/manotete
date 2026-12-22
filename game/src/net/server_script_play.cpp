#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/play/music.h"

namespace manotete::game::net {
namespace {
/// The silence a line keeps after its voice drained, so two lines never run
/// into each other without a breath between them.
constexpr std::uint64_t script_line_gap_ms = 700;

/// The shortest and longest a voiceless line holds the room, estimated from its
/// length so a text-only script still reads at a human pace.
constexpr std::uint64_t script_line_min_ms = 1400;

constexpr std::uint64_t script_line_max_ms = 9000;

/// How long one UTF-8 byte of line text holds on its own: a CJK character costs
/// three bytes and an English letter one, which roughly matches reading speed
/// in both.
constexpr std::uint64_t script_line_byte_ms = 45;

std::uint64_t script_line_duration_ms(std::string_view text) {
    const std::uint64_t estimate = text.size() * script_line_byte_ms;
    return std::clamp(estimate, script_line_min_ms, script_line_max_ms);
}

/// The map one script binds in the store holding it, or nullptr when that store
/// lost it.
const data::map *script_map(const data::store &store,
                            const data::script_document &script) {
    if (script.map_id.empty()) {
        return nullptr;
    }

    for (const data::map &map_data : store.maps()) {
        if (map_data.id == script.map_id) {
            return &map_data;
        }
    }

    return nullptr;
}

/// The character as the room runtime wants it, so the voice pipeline can read
/// its sample and its translation settings.
play::character runtime_speaker(const data::store &store,
                                const data::character &source) {
    play::character character;

    character.id = source.id;
    character.name = source.name;
    character.color = source.color;
    character.gender = source.gender;
    character.humanoid = source.humanoid;
    character.speech_language = source.speech_language;
    character.terms = source.terms;
    character.voice_rel = source.voice;
    character.voice = store.path(source.voice);
    character.fish_audio_voice = source.fish_audio_voice;
    character.loaded = true;

    return character;
}

/// The playlist slot `music_id` takes for the room, or no music when the script
/// binds another map or the room playlist does not carry the track. `playlist`
/// is the room's own playlist, built once per playback instead of once per
/// line.
std::uint32_t script_music_slot(const server_state &state, bool same_map,
                                const std::vector<std::size_t> &playlist,
                                std::string_view music_id) {
    if (music_id.empty() || !same_map) {
        return no_music_index;
    }

    for (std::size_t position = 0; position < playlist.size(); ++position) {
        if (state.owner->map.musics.at(playlist.at(position)).id == music_id) {
            return static_cast<std::uint32_t>(position);
        }
    }

    return no_music_index;
}

/// The index of the speaking character in the playback's speaker table,
/// resolving it the first time a line speaks with it, so a whole script shares
/// one runtime copy of each character's settings.
std::uint32_t playback_speaker(std::vector<play::character> &speakers,
                               const data::store &store,
                               const data::character &source) {
    for (std::size_t index = 0; index < speakers.size(); ++index) {
        if (speakers.at(index).id == source.id) {
            return static_cast<std::uint32_t>(index);
        }
    }

    speakers.push_back(runtime_speaker(store, source));

    return static_cast<std::uint32_t>(speakers.size() - 1);
}

/// The whole cast indexed by id, resolved once per playback: every line draws
/// from the same library, so a line costs a lookup, not a scan.
using character_cast =
    std::unordered_map<std::string_view, const data::character *>;

/// The character a line speaks as: its own speaker first, otherwise the first
/// actor on the line the library knows.
const data::character *resolve_speaker(const character_cast &cast,
                                       const data::script_line &line) {
    if (const auto found = cast.find(line.speaker); found != cast.end()) {
        return found->second;
    }

    for (const data::script_actor &actor : line.actors) {
        if (const auto found = cast.find(actor.character_id);
            found != cast.end()) {
            return found->second;
        }
    }

    return nullptr;
}

/// One actor entry resolved against the library; nothing when the character
/// was deleted since the script was written. The staged framing is the matched
/// expression's own; an actor whose expression the library lost keeps the
/// character-level legacy flag.
std::optional<server_script_actor>
flatten_actor(const character_cast &cast, std::string_view rel_prefix,
              const data::script_actor &actor) {
    const auto found = cast.find(actor.character_id);

    if (found == cast.end()) {
        return std::nullopt;
    }

    const data::character &owner = *found->second;

    server_script_actor staged_actor;
    staged_actor.humanoid = owner.humanoid;

    staged_actor.position =
        static_cast<std::uint32_t>(std::clamp(actor.position, 0, 2));

    for (const data::expression &expression_data : owner.expressions) {
        if (expression_data.name == actor.expression ||
            expression_data.sprite == actor.expression) {
            staged_actor.sprite =
                std::string{rel_prefix} + expression_data.sprite;

            staged_actor.humanoid = !expression_data.non_humanoid;
            break;
        }
    }

    return staged_actor;
}

/// The floor image the bound map shows for a script scene, empty when the
/// script binds no map or the scene index went stale.
std::string scene_background(const data::map *bound_map,
                             std::optional<int> map_scene) {
    if (bound_map == nullptr || !map_scene.has_value() ||
        static_cast<std::size_t>(*map_scene) >= bound_map->scenes.size()) {
        return std::string{};
    }

    return bound_map->scenes.at(static_cast<std::size_t>(*map_scene)).image;
}

/// Whether the bound map scene a script entry names echoes indoors; a script
/// that binds no map scene, or one whose index went stale, echoes nowhere.
bool scene_echo(const data::map *bound_map, std::optional<int> map_scene) {
    if (bound_map == nullptr || !map_scene.has_value() ||
        static_cast<std::size_t>(*map_scene) >= bound_map->scenes.size()) {
        return false;
    }

    return bound_map->scenes.at(static_cast<std::size_t>(*map_scene))
        .indoor_echo;
}

/// One line in broadcast form: text, voice, music slot, speaker identity and
/// resolved cast.
server_script_line flatten_line(const server_state &state,
                                const data::store &store,
                                std::string_view rel_prefix, bool same_map,
                                const std::vector<std::size_t> &playlist,
                                const character_cast &cast,
                                std::string_view background, bool echo,
                                const data::script_line &line,
                                std::vector<play::character> &speakers) {
    server_script_line staged;

    staged.background = background.empty()
                            ? std::string{}
                            : std::string{rel_prefix} + std::string{background};

    staged.echo = echo;

    staged.text = line.text;
    staged.speech = line.spoken_text;

    staged.voice = line.voice_ready && !line.voice.empty()
                       ? store.path(line.voice)
                       : std::string{};

    staged.music = script_music_slot(state, same_map, playlist, line.music_id);

    staged.tone = line.tone;

    const data::character *speaker = resolve_speaker(cast, line);

    if (speaker != nullptr) {
        staged.name = speaker->name;
        staged.color = speaker->color;
        staged.speaker = playback_speaker(speakers, store, *speaker);
        staged.has_speaker = true;
    }

    for (const data::script_actor &actor : line.actors) {
        if (std::optional<server_script_actor> staged_actor =
                flatten_actor(cast, rel_prefix, actor)) {
            staged.actors.push_back(std::move(*staged_actor));
        }
    }

    return staged;
}

/// Flattens every line of one document into the form a playback broadcasts, so
/// the script itself is no longer needed once the playback starts. The cast
/// the lines speak with lands in `speakers`, indexed by each line.
std::vector<server_script_line>
flatten_script(const server_state &state, const data::store &store,
               std::string_view rel_prefix, const data::script_document &script,
               const data::map *bound_map,
               std::vector<play::character> &speakers) {
    std::vector<server_script_line> lines;

    character_cast cast;

    for (const data::character &character_data : store.characters()) {
        cast.emplace(character_data.id, &character_data);
    }

    // The script's own snapshot speaks for characters the host library lost,
    // so a line never loses its speaker, name and colour to a deletion.
    for (const data::character &captured : script.snapshot.characters) {
        cast.emplace(captured.id, &captured);
    }

    const bool same_map =
        bound_map != nullptr && state.owner->map.id == bound_map->id;

    const std::vector<std::size_t> playlist =
        same_map ? play::global_playlist(state.owner->map)
                 : std::vector<std::size_t>{};

    for (const data::script_scene_entry &entry : script.scenes) {
        const std::string background =
            scene_background(bound_map, entry.map_scene);

        const bool echo = scene_echo(bound_map, entry.map_scene);

        for (const data::script_line &line : entry.lines) {
            lines.push_back(flatten_line(state, store, rel_prefix, same_map,
                                         playlist, cast, background, echo, line,
                                         speakers));
        }
    }

    return lines;
}

message_script_line line_message(const server_state &state, std::size_t index) {
    const server_script_playback &playback = state.script_playback;
    const server_script_line &line = playback.lines.at(index);

    message_script_line message{};

    message.line = static_cast<std::uint32_t>(index + 1);
    message.total_lines = static_cast<std::uint32_t>(playback.lines.size());
    message.utterance = playback.utterance;
    message.voiced = line.voice.empty() ? 0 : 1;
    message.preset_voiced = line.voice.empty() ? 0 : 1;
    message.echo = line.echo ? 1 : 0;

    wire_copy(message.background, line.background);
    wire_copy(message.name, line.name);
    wire_copy(message.text, line.text);

    std::ranges::copy(line.color, message.color.begin());

    message.actor_count = static_cast<std::uint32_t>(
        std::min(line.actors.size(), max_script_actors));

    for (std::uint32_t actor = 0; actor < message.actor_count; ++actor) {
        message_script_actor *target = &message.actors.at(actor);
        const server_script_actor &source = line.actors.at(actor);

        wire_copy(target->sprite, source.sprite);
        target->position = source.position;
        target->humanoid = source.humanoid ? 1 : 0;
    }

    return message;
}

void send_script_state(server_state &state, std::uint32_t peer) {
    const server_script_playback &playback = state.script_playback;

    if (!playback.active) {
        return;
    }

    message_script_state status{};

    status.active = 1;
    status.total_lines = static_cast<std::uint32_t>(playback.lines.size());
    wire_copy(status.name, playback.name);

    state.send(peer, msg::ScriptState, &status, sizeof(status));

    const message_script_line message = line_message(state, playback.line);

    // The joiner must hear what is left of the line: a voice still playing
    // replays from its own cache, while a line whose voice already drained
    // arrives as text alone.
    message_script_line joining = message;

    joining.utterance = playback.utterance;
    joining.voiced = playback.utterance != 0 ? 1 : 0;
    joining.preset_voiced = playback.utterance != 0 ? message.preset_voiced : 0;

    state.send(peer, msg::ScriptLine, &joining, sizeof(joining));
}

/// Publishes one line: switches the music, names the staged line, starts its
/// voice and tells every bot what the story said.
void stage_line(server_state &state) {
    server_script_playback &playback = state.script_playback;

    if (!playback.active || playback.line >= playback.lines.size()) {
        return;
    }

    const server_script_line &line = playback.lines.at(playback.line);
    const std::uint64_t now = SDL_GetTicks();

    playback.next_line_ticks = 0;
    playback.utterance = 0;

    if (line.music != playback.music) {
        playback.music = line.music;
        broadcast_global_music(*state.owner, line.music);
    }

    message_script_line message = line_message(state, playback.line);

    // A recorded line plays its file; a line without one synthesizes through
    // the room's speech stage when the speaking character owns a sample, so a
    // script keeps its voices on a client that never imported the document.
    if (!line.voice.empty()) {
        playback.utterance = state.next_script_utterance++;

        message.voiced = 1;
        message.preset_voiced = 1;
        message.utterance = playback.utterance;
    } else if (line.has_speaker && !line.text.empty() &&
               state.owner->voice_synthesis && state.owner->voice != nullptr &&
               assets::voice_source_available({
                   .provider = state.owner->voice_backend.online.tts_provider,
                   .sample = playback.speakers.at(line.speaker).voice,
                   .reference_id =
                       playback.speakers.at(line.speaker).fish_audio_voice,
               })) {
        const std::string &speech =
            line.speech.empty() ? line.text : line.speech;

        // The synthesized voice pins the same reserved-range id a recorded
        // line's file gets, so a client exempts it from the player checks
        // exactly like the recorded one.
        const std::uint32_t script_id = state.next_script_utterance;

        playback.utterance = server_detail::synthesize(
            *state.owner, playback.voice_speaker,
            static_cast<std::int32_t>(playback.voice_scene), speech,
            playback.speakers.at(line.speaker), line.tone, script_id);

        // The counter advances only once the queue really took the id, so a
        // refused request leaves the slot for the next line instead of
        // burning a reserved id on nothing.
        if (playback.utterance != 0) {
            ++state.next_script_utterance;
        }

        message.voiced = playback.utterance != 0 ? 1 : 0;
        message.preset_voiced = 0;
        message.utterance = playback.utterance;
    } else {
        message.voiced = 0;
        message.preset_voiced = 0;
    }

    // The lines only players in the room draw: a peer still loading or
    // previewing must not collect the story into its history.
    state.broadcast(msg::ScriptLine, &message, sizeof(message), true);

    if (playback.utterance != 0) {
        const server_detail::voice_stream_id line_id{
            .utterance = playback.utterance,
            .speaker = playback.voice_speaker,
            .scene = static_cast<std::int32_t>(playback.voice_scene),
        };

        if (!line.voice.empty()) {
            server_detail::start_preset_voice(state, line_id, line.voice);
        }

        server_detail::voice_stream_publish(state, line_id, now);
    } else {
        playback.next_line_ticks = now + script_line_duration_ms(line.text);
    }

    bot_hear_script_line(state, line.name, line.text);
}

/// Ends the playback, optionally moving every player to the configured scene.
void finish_script(server_state &state, bool teleport) {
    server_script_playback &playback = state.script_playback;

    std::int32_t target = playback.teleport_scene.value_or(no_scene_wire);
    const std::uint32_t resume_music = playback.resume_music;

    playback.active = false;
    playback.utterance = 0;
    playback.next_line_ticks = 0;
    playback.music = no_music_index;
    playback.resume_music = no_music_index;

    // A serving room stays small between plays, so a finished playback gives
    // even the buffers of its last script back at once.
    playback.name.clear();

    playback.lines = {};
    playback.speakers = {};

    message_script_state status{};

    status.active = 0;
    state.broadcast(msg::ScriptState, &status, sizeof(status), true);

    resume_room_music(state, resume_music);

    bot_resume_script(state);

    const data::map *map_data = server_map(state);

    if (!teleport || target < 0 || map_data == nullptr ||
        static_cast<std::size_t>(target) >= map_data->scenes.size()) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    for (server_peer &peer : state.peers) {
        if (!peer.ingame || peer.info.scene == target) {
            continue;
        }

        peer.info.scene = target;

        if (!peer.observer) {
            peer.info.stand = 0;
        }

        peer.state_change_ticks = now;
        roles_mirror(state, peer);
    }

    broadcast_room(state);
}
} // namespace

namespace server_detail {
script_error script_start(server_state &state, std::string_view name,
                          std::optional<std::int32_t> teleport_scene) {
    if (state.script_playback.active) {
        return script_error::AlreadyPlaying;
    }

    if (name.empty() || state.owner == nullptr ||
        state.owner->game == nullptr || state.owner->game->data == nullptr) {
        return script_error::NotFound;
    }

    server_script *entry = nullptr;

    for (server_script &candidate : state.scripts) {
        if (candidate.name == name) {
            entry = &candidate;
            break;
        }
    }

    if (entry == nullptr) {
        return script_error::NotFound;
    }

    if (!script_ready(state, *entry)) {
        return script_error::NotReady;
    }

    // A host script reads from the host's library; an uploaded snapshot reads
    // from its own extracted store and publishes every file under its prefix.
    const data::store *store = nullptr;
    std::string rel_prefix;

    if (entry->uploaded) {
        if (entry->store == nullptr) {
            return script_error::NotReady;
        }

        store = entry->store.get();
        rel_prefix = entry->rel_prefix;
    } else {
        store = state.owner->game->data.get();
    }

    const data::script_document *script = nullptr;

    for (const data::script_document &candidate : store->scripts()) {
        if (candidate.id == entry->script_id) {
            script = &candidate;
            break;
        }
    }

    if (script == nullptr) {
        return script_error::NotReady;
    }

    const data::map *bound_map = script_map(*store, *script);

    // A host whose library lost the bound map still plays the script from its
    // own captured copy, exactly like a device that imported the package.
    if (bound_map == nullptr && script->snapshot.bound_map.has_value()) {
        bound_map = &*script->snapshot.bound_map;
    }

    std::vector<play::character> speakers;

    std::vector<server_script_line> lines =
        flatten_script(state, *store, rel_prefix, *script, bound_map, speakers);

    if (lines.empty()) {
        return script_error::NotReady;
    }

    server_script_playback &playback = state.script_playback;

    playback.active = true;
    playback.name = entry->name;
    playback.lines = std::move(lines);
    playback.speakers = std::move(speakers);
    playback.line = 0;
    playback.next_line_ticks = 0;
    playback.utterance = 0;
    playback.music = no_music_index;
    playback.teleport_scene = teleport_scene;
    playback.voice_speaker = state.owner->self_id;

    playback.voice_scene =
        static_cast<std::uint32_t>(state.owner->current_scene().value_or(0));

    // The script's own music replaces the room's background for the whole
    // playback, and the first line stages it with the line itself. The room's
    // current track is remembered so it comes back afterwards.
    playback.resume_music = state.music_index;

    stop_room_music(state);
    broadcast_global_music(*state.owner, no_music_index);

    message_script_state status{};

    status.active = 1;
    status.total_lines = static_cast<std::uint32_t>(playback.lines.size());
    wire_copy(status.name, playback.name);

    state.broadcast(msg::ScriptState, &status, sizeof(status), true);

    stage_line(state);

    return script_error::None;
}

bool script_play(server_state &state, std::string_view name,
                 std::optional<std::int32_t> teleport_scene) {
    return script_start(state, name, teleport_scene) == script_error::None;
}

void script_stop(server_state &state, bool teleport) {
    if (!state.script_playback.active) {
        return;
    }

    finish_script(state, teleport);
}

void update_script_playback(server_state &state) {
    server_script_playback &playback = state.script_playback;

    if (!playback.active) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    if (playback.utterance != 0) {
        const std::optional<std::uint64_t> finished_at =
            voice_stream_finished_at(state, playback.utterance);

        if (finished_at.has_value()) {
            playback.utterance = 0;
            playback.next_line_ticks = *finished_at + script_line_gap_ms;
        }
    }

    if (playback.next_line_ticks == 0 || now < playback.next_line_ticks) {
        return;
    }

    ++playback.line;

    if (playback.line >= playback.lines.size()) {
        finish_script(state, true);
        return;
    }

    stage_line(state);
}

void script_send_state(server_state &state, std::uint32_t peer) {
    send_script_state(state, peer);
}
} // namespace server_detail
} // namespace manotete::game::net
