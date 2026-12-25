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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/play/music.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t script_line_gap_ms = 700;
constexpr std::uint64_t script_line_min_ms = 1400;
constexpr std::uint64_t script_line_max_ms = 9000;
constexpr std::uint64_t script_line_byte_ms = 45;

std::uint64_t script_line_duration_ms(std::string_view text) {
    const std::uint64_t estimate = text.size() * script_line_byte_ms;
    return std::clamp(estimate, script_line_min_ms, script_line_max_ms);
}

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

using character_cast =
    std::unordered_map<std::string_view, const data::character *>;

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

std::string scene_background(const data::map *bound_map,
                             std::optional<int> map_scene) {
    if (bound_map == nullptr || !map_scene.has_value() ||
        static_cast<std::size_t>(*map_scene) >= bound_map->scenes.size()) {
        return std::string{};
    }

    return bound_map->scenes.at(static_cast<std::size_t>(*map_scene)).image;
}

bool scene_echo(const data::map *bound_map, std::optional<int> map_scene) {
    if (bound_map == nullptr || !map_scene.has_value() ||
        static_cast<std::size_t>(*map_scene) >= bound_map->scenes.size()) {
        return false;
    }

    return bound_map->scenes.at(static_cast<std::size_t>(*map_scene))
        .indoor_echo;
}

struct server_script_play_io {
    static std::uint32_t
    playback_speaker(std::vector<play::character> &speakers,
                     const data::store &store, const data::character &source) {
        for (std::size_t index = 0; index < speakers.size(); ++index) {
            if (speakers.at(index).id == source.id) {
                return static_cast<std::uint32_t>(index);
            }
        }

        speakers.push_back(runtime_speaker(store, source));

        return static_cast<std::uint32_t>(speakers.size() - 1);
    }
};
} // namespace

std::uint32_t
server_state::script_music_slot(bool same_map,
                                const std::vector<std::size_t> &playlist,
                                std::string_view music_id) {
    if (music_id.empty() || !same_map) {
        return no_music_index;
    }

    for (std::size_t position = 0; position < playlist.size(); ++position) {
        if (owner()->room().map.musics.at(playlist.at(position)).id ==
            music_id) {
            return static_cast<std::uint32_t>(position);
        }
    }

    return no_music_index;
}

server_script_line server_state::flatten_line(
    const data::store &store, std::string_view rel_prefix, bool same_map,
    const std::vector<std::size_t> &playlist, const character_cast &cast,
    std::string_view background, bool echo, const data::script_line &line,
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

    staged.music = script_music_slot(same_map, playlist, line.music_id);

    staged.tone = line.tone;

    const data::character *speaker = resolve_speaker(cast, line);

    if (speaker != nullptr) {
        staged.name = speaker->name;
        staged.color = speaker->color;

        staged.speaker =
            server_script_play_io::playback_speaker(speakers, store, *speaker);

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

std::vector<server_script_line> server_state::flatten_script(
    const data::store &store, std::string_view rel_prefix,
    const data::script_document &script, const data::map *bound_map,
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
        bound_map != nullptr && owner()->room().map.id == bound_map->id;

    const std::vector<std::size_t> playlist =
        same_map ? play::global_playlist(owner()->room().map)
                 : std::vector<std::size_t>{};

    for (const data::script_scene_entry &entry : script.scenes) {
        const std::string background =
            scene_background(bound_map, entry.map_scene);

        const bool echo = scene_echo(bound_map, entry.map_scene);

        for (const data::script_line &line : entry.lines) {
            lines.push_back(flatten_line(store, rel_prefix, same_map, playlist,
                                         cast, background, echo, line,
                                         speakers));
        }
    }

    return lines;
}

message_script_line server_state::line_message(std::size_t index) {
    const server_script_playback &playback = script_playback();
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

void server_state::send_script_state(std::uint32_t peer) {
    const server_script_playback &playback = script_playback();

    if (!playback.active) {
        return;
    }

    message_script_state status{};

    status.active = 1;
    status.total_lines = static_cast<std::uint32_t>(playback.lines.size());
    wire_copy(status.name, playback.name);

    send(peer, msg::ScriptState, &status, sizeof(status));

    const message_script_line message = line_message(playback.line);

    // The joiner must hear what is left of the line: a voice still playing
    // replays from its own cache, while a line whose voice already drained
    // arrives as text alone.
    message_script_line joining = message;

    joining.utterance = playback.utterance;
    joining.voiced = playback.utterance != 0 ? 1 : 0;
    joining.preset_voiced = playback.utterance != 0 ? message.preset_voiced : 0;

    send(peer, msg::ScriptLine, &joining, sizeof(joining));
}

void server_state::stage_line() {
    server_script_playback &playback = script_playback();

    if (!playback.active || playback.line >= playback.lines.size()) {
        return;
    }

    const server_script_line &line = playback.lines.at(playback.line);
    const std::uint64_t now = SDL_GetTicks();

    playback.next_line_ticks = 0;
    playback.utterance = 0;

    if (line.music != playback.music) {
        playback.music = line.music;
        broadcast_global_music(line.music);
    }

    message_script_line message = line_message(playback.line);

    // A recorded line plays its file; a line without one synthesizes through
    // the room's speech stage when the speaking character owns a sample, so a
    // script keeps its voices on a client that never imported the document.
    if (!line.voice.empty()) {
        playback.utterance = next_script_utterance()++;

        message.voiced = 1;
        message.preset_voiced = 1;
        message.utterance = playback.utterance;
    } else if (line.has_speaker && !line.text.empty() &&
               owner()->room().voice_synthesis &&
               owner()->context().voice != nullptr &&
               assets::voice_source_available({
                   .provider =
                       owner()->context().voice_backend.online.tts_provider,
                   .sample = playback.speakers.at(line.speaker).voice,
                   .reference_id =
                       playback.speakers.at(line.speaker).fish_audio_voice,
               })) {
        const std::string &speech =
            line.speech.empty() ? line.text : line.speech;

        // The synthesized voice pins the same reserved-range id a recorded
        // line's file gets, so a client exempts it from the player checks
        // exactly like the recorded one.
        const std::uint32_t script_id = next_script_utterance();

        playback.utterance = owner()->synthesize(
            playback.voice_speaker,
            static_cast<std::int32_t>(playback.voice_scene), speech,
            playback.speakers.at(line.speaker), line.tone, script_id);

        // The counter advances only once the queue really took the id, so a
        // refused request leaves the slot for the next line instead of
        // burning a reserved id on nothing.
        if (playback.utterance != 0) {
            ++next_script_utterance();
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
    broadcast(msg::ScriptLine, &message, sizeof(message), true);

    if (playback.utterance != 0) {
        const server_detail::voice_stream_id line_id{
            .utterance = playback.utterance,
            .speaker = playback.voice_speaker,
            .scene = static_cast<std::int32_t>(playback.voice_scene),
        };

        if (!line.voice.empty()) {
            start_preset_voice(line_id, line.voice);
        }

        voice_stream_publish(line_id, now);
    } else {
        playback.next_line_ticks = now + script_line_duration_ms(line.text);
    }

    bot_hear_script_line(line.name, line.text);
}

void server_state::finish_script(bool teleport) {
    server_script_playback &playback = script_playback();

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
    broadcast(msg::ScriptState, &status, sizeof(status), true);

    resume_room_music(resume_music);

    bot_resume_script();

    const data::map *map_data = server_map();

    if (!teleport || target < 0 || map_data == nullptr ||
        static_cast<std::size_t>(target) >= map_data->scenes.size()) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    for (server_peer &peer : peers()) {
        if (!peer.ingame || peer.info.scene == target) {
            continue;
        }

        peer.info.scene = target;

        if (!peer.observer) {
            peer.info.stand = 0;
        }

        peer.state_change_ticks = now;
        roles_mirror(peer);
        item_remember_scene(peer);
    }

    broadcast_room();
} // namespace

namespace server_detail {}

script_error
server_state::script_start(std::string_view name,
                           std::optional<std::int32_t> teleport_scene) {
    if (script_playback().active) {
        return script_error::AlreadyPlaying;
    }

    if (name.empty() || owner() == nullptr ||
        owner()->context().game == nullptr ||
        owner()->context().game->data() == nullptr) {
        return script_error::NotFound;
    }

    server_script *entry = nullptr;

    for (server_script &candidate : scripts()) {
        if (candidate.name == name) {
            entry = &candidate;
            break;
        }
    }

    if (entry == nullptr) {
        return script_error::NotFound;
    }

    if (!script_ready(*entry)) {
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
        store = owner()->context().game->data();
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
        flatten_script(*store, rel_prefix, *script, bound_map, speakers);

    if (lines.empty()) {
        return script_error::NotReady;
    }

    server_script_playback &playback = script_playback();

    playback.active = true;
    playback.name = entry->name;
    playback.lines = std::move(lines);
    playback.speakers = std::move(speakers);
    playback.line = 0;
    playback.next_line_ticks = 0;
    playback.utterance = 0;
    playback.music = no_music_index;
    playback.teleport_scene = teleport_scene;
    playback.voice_speaker = owner()->room().self_id;

    playback.voice_scene =
        static_cast<std::uint32_t>(owner()->room().current_scene().value_or(0));

    // The script's own music replaces the room's background for the whole
    // playback, and the first line stages it with the line itself. The room's
    // current track is remembered so it comes back afterwards.
    playback.resume_music = music_index();

    stop_room_music();
    broadcast_global_music(no_music_index);

    message_script_state status{};

    status.active = 1;
    status.total_lines = static_cast<std::uint32_t>(playback.lines.size());
    wire_copy(status.name, playback.name);

    broadcast(msg::ScriptState, &status, sizeof(status), true);

    stage_line();

    return script_error::None;
}

bool server_state::script_play(std::string_view name,
                               std::optional<std::int32_t> teleport_scene) {
    return script_start(name, teleport_scene) == script_error::None;
}

void server_state::script_stop(bool teleport) {
    if (!script_playback().active) {
        return;
    }

    finish_script(teleport);
}

void server_state::update_script_playback() {
    server_script_playback &playback = script_playback();

    if (!playback.active) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    if (playback.utterance != 0) {
        const std::optional<std::uint64_t> finished_at =
            voice_stream_finished_at(playback.utterance);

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
        finish_script(true);
        return;
    }

    stage_line();
}

void server_state::script_send_state(std::uint32_t peer) {
    send_script_state(peer);
} // namespace server_detail
} // namespace manotete::game::net
