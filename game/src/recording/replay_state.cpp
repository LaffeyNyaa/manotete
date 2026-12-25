#include "manotete/game/recording/replay_state.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <ranges>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"

namespace manotete::game::recording {
namespace {
std::string resolve_asset(const std::string &directory,
                          const std::string &rel) {
    return rel.empty() ? std::string{} : definition::asset_path(directory, rel);
}

play::map make_map(const std::string &directory,
                   const map_definition &definition) {
    play::map result;
    result.id = definition.id;
    result.name = definition.name;
    result.thumbnail = resolve_asset(directory, definition.thumbnail);
    result.spawn_scene = definition.spawn_scene;
    result.scenes.reserve(definition.scenes.size());

    std::ranges::transform(definition.scenes, std::back_inserter(result.scenes),
                           [&directory](const scene_definition &source) {
                               play::scene converted;
                               converted.name = source.name;

                               converted.image =
                                   resolve_asset(directory, source.image);

                               converted.position = source.position;
                               converted.yaw = source.yaw;
                               converted.indoor_echo = source.indoor_echo;
                               converted.adjacent = source.adjacent;
                               converted.music_id = source.music_id;
                               return converted;
                           });

    result.musics.reserve(definition.musics.size());

    std::ranges::transform(definition.musics, std::back_inserter(result.musics),
                           [&directory](const music_definition &source) {
                               play::music converted;
                               converted.id = source.id;
                               converted.name = source.name;
                               converted.rel = source.rel;

                               converted.path =
                                   resolve_asset(directory, source.rel);

                               converted.gain = source.gain;
                               converted.global = source.global;
                               return converted;
                           });

    return result;
}

play::character make_character(const std::string &directory,
                               const character_definition &definition) {
    play::character result;
    result.id = definition.id;
    result.name = definition.name;
    result.color = definition.color;
    result.humanoid = definition.humanoid;
    result.loaded = true;
    result.expressions.reserve(definition.expressions.size());

    std::ranges::transform(
        definition.expressions, std::back_inserter(result.expressions),
        [&directory](const play::expression &source) {
            play::expression converted;
            converted.name = source.name;
            converted.rel = source.rel;
            converted.non_humanoid = source.non_humanoid;
            converted.path = resolve_asset(directory, source.rel);
            return converted;
        });

    return result;
}

std::optional<int> spawn_listener_scene(const play::map &room_map) {
    if (room_map.scenes.empty()) {
        return std::nullopt;
    }

    if (room_map.spawn_scene.has_value() &&
        static_cast<std::size_t>(*room_map.spawn_scene) <
            room_map.scenes.size()) {
        return room_map.spawn_scene;
    }

    return 0;
}

std::string recorded_character_id(const play::player &member) {
    return std::string(net::wire_text(member.info.character_id));
}

/// Rebuilds the staged line the play screen draws from a recorded one, with
/// every asset path resolved against the recording's own package.
/// @param directory Recording directory name, relative to the library root.
/// @param value Value read from the parsed structure without taking ownership.
/// @throws std::bad_alloc when allocating state or buffers.
play::script_line staged_script_line(const std::string &directory,
                                     const script_line_event &value) {
    play::script_line line;

    line.background = resolve_asset(directory, value.background);
    line.name = value.name;
    line.color = value.color;
    line.text = value.text;
    line.line = value.line;
    line.total_lines = value.total_lines;
    line.utterance = value.utterance;
    line.voiced = value.voiced;
    line.preset_voiced = value.preset_voiced;
    line.echo = value.echo;

    line.actors.reserve(value.actors.size());

    for (const script_actor_event &actor : value.actors) {
        play::script_actor staged;
        staged.sprite = resolve_asset(directory, actor.sprite);
        staged.position = actor.position;
        staged.humanoid = actor.humanoid;
        line.actors.push_back(std::move(staged));
    }

    return line;
}

/// Collects the package files the replay may resolve: the item images and the
/// voices whose bytes the recording really carries, so the play screen never
/// touches the disk on a frame.
/// @param directory Recording directory name, relative to the library root.
/// @param out Source whose events are read and whose availability lists grow.
/// @throws std::bad_alloc when an availability list or a path string grows.
void collect_available_assets(const std::string &directory,
                              replay_source &out) {
    for (const event &value : out.events) {
        if (value.kind == event_kind::Item && value.item.has_image != 0) {
            const std::string rel = item::image_rel(value.item.image_hash);

            if (engine::platform::file::file_io::exists(
                    definition::asset_path(directory, rel))) {
                std::vector<std::array<std::uint8_t, item::hash_size>> &hashes =
                    out.available_item_images;

                if (std::ranges::find(hashes, value.item.image_hash) ==
                    hashes.end()) {
                    hashes.push_back(value.item.image_hash);
                }
            }

            continue;
        }

        if (value.kind != event_kind::Voice || value.voice.utterance == 0 ||
            value.voice.file.empty()) {
            continue;
        }

        if (engine::platform::file::file_io::exists(
                definition::voice_path(directory, value.voice.file))) {
            out.available_utterances.push_back(value.voice.utterance);
        }
    }

    std::ranges::sort(out.available_utterances);

    out.available_utterances.erase(
        std::ranges::unique(out.available_utterances).begin(),
        out.available_utterances.end());
}

/// Orders the recorded voice events by their start and indexes the utterance
/// each one belongs to, both done once on the loading worker.
/// @param out Source whose voice schedule and utterance map grow.
/// @throws std::bad_alloc when the schedule or the utterance map grows.
void collect_voice_schedule(replay_source &out) {
    out.voice_schedule.reserve(out.events.size());

    for (std::size_t index = 0; index < out.events.size(); ++index) {
        const event &value = out.events.at(index);

        if (value.kind != event_kind::Voice) {
            continue;
        }

        if (value.voice.duration_ms != 0) {
            out.voice_schedule.push_back(index);
        }

        if (value.voice.utterance == 0) {
            continue;
        }

        if (out.utterance_events == nullptr) {
            out.utterance_events =
                std::make_unique<std::map<std::uint32_t, std::size_t>>();
        }

        out.utterance_events->emplace(value.voice.utterance, index);
    }

    std::ranges::stable_sort(out.voice_schedule,
                             [&out](std::size_t left, std::size_t right) {
                                 return out.events.at(left).voice.start_ms <
                                        out.events.at(right).voice.start_ms;
                             });
}
} // namespace

bool replay_state::load_replay_source(const std::string &directory,
                                      replay_source &out, std::string &error) {
    map_definition map_recorded;

    if (!definition::read_map_definition(directory, map_recorded, error)) {
        return false;
    }

    std::vector<character_definition> characters_recorded;

    if (!definition::read_character_definitions(directory, characters_recorded,
                                                error)) {
        return false;
    }

    std::vector<event> events_recorded;

    if (!journal_io::read_events(
            engine::platform::file::join(
                {.directory = directory, .name = events_name}),
            events_recorded, error)) {
        return false;
    }

    out = replay_source{};
    out.directory = directory;

    manifest meta;
    std::string manifest_error;

    if (manifest_io::read_manifest(directory, meta, manifest_error)) {
        out.protocol_version = meta.protocol_version;
    }

    out.map = make_map(directory, map_recorded);
    out.characters.reserve(characters_recorded.size());

    std::ranges::transform(
        characters_recorded, std::back_inserter(out.characters),
        [&directory](const character_definition &definition) {
            return make_character(directory, definition);
        });

    out.events = std::move(events_recorded);

    if (std::cmp_less(out.protocol_version, net::protocol_version)) {
        replay_state::pair_legacy_voice_utterances(out.events);
    }

    if (!out.events.empty()) {
        out.duration_ms = out.events.back().time_ms;
    }

    collect_available_assets(directory, out);
    collect_voice_schedule(out);
    return true;
}

void replay_state::pair_legacy_voice_utterances(std::vector<event> &events) {
    /// Voice events waiting to be claimed, keyed by speaker and ordered by
    /// start time then event index, so each chat takes the earliest unclaimed
    /// voice that starts at or after it without rescanning the journal.
    using voice_slot = std::pair<std::uint64_t, std::size_t>;

    std::unordered_map<std::uint32_t, std::set<voice_slot>> unclaimed;

    for (std::size_t index = 0; index < events.size(); ++index) {
        const event &candidate = events.at(index);

        if (candidate.kind != event_kind::Voice ||
            candidate.voice.speaker == 0 || candidate.voice.utterance == 0) {
            continue;
        }

        unclaimed[candidate.voice.speaker].emplace(candidate.voice.start_ms,
                                                   index);
    }

    for (std::size_t index = 0; index < events.size(); ++index) {
        event &chat = events.at(index);

        if (chat.kind != event_kind::Chat || chat.chat.speaker == 0 ||
            chat.chat.utterance != 0) {
            continue;
        }

        const auto available = unclaimed.find(chat.chat.speaker);

        if (available == unclaimed.end() || available->second.empty()) {
            continue;
        }

        const auto matched = available->second.lower_bound({chat.time_ms, 0});

        if (matched == available->second.end()) {
            continue;
        }

        chat.chat.utterance = events.at(matched->second).voice.utterance;
        available->second.erase(matched);
    }
}

play::room base_room(const replay_source &source,
                     std::uint64_t history_revision_seed) {
    play::room target;
    target.map = source.map;
    target.map_id = source.map.id;
    target.map_name = source.map.name;
    target.map_loaded = !source.map.scenes.empty();
    target.observer = true;
    target.self_id = 0;
    target.listener_scene = spawn_listener_scene(source.map);
    target.next_history_revision = history_revision_seed;
    return target;
}

void replay_state::attach_characters(
    play::room &target, const std::vector<play::character> &characters) {
    for (play::player &member : target.players) {
        const std::string id = recorded_character_id(member);

        if (id.empty() ||
            (member.character.loaded && member.character.id == id)) {
            continue;
        }

        for (const play::character &candidate : characters) {
            if (candidate.id == id) {
                member.character = candidate;
                break;
            }
        }
    }
}

void replay_state::apply_event(play::room &target, const event &value,
                               const std::vector<play::character> &characters,
                               const std::string &directory,
                               replay_cursor &cursor) {
    switch (value.kind) {
    case event_kind::Room:
        play::room::apply_room_state(target, value.room.state, true);

        target.self_id = 0;
        target.observer = true;
        replay_state::attach_characters(target, characters);
        break;

    case event_kind::Chat: {
        const std::uint32_t generation = target.dialog_generation;

        // A recorded broadcast keeps the speakerless chat event: speaker 0 is
        // not a player, so it replays as the speakerless utterance every
        // scene sees.
        if (value.chat.speaker == 0) {
            play::room::handle_broadcast(target, value.chat.text);
        } else {
            play::room::handle_chat(target, value.chat.speaker, value.chat.text,
                                    value.chat.utterance,
                                    value.chat.preset_voiced);
        }

        if (target.dialog_generation != generation) {
            cursor.dialog_time_ms = value.time_ms;
        }

        break;
    }

    case event_kind::Voice:
        break;

    case event_kind::Music:
        target.global_music_index = value.music.index;
        break;

    case event_kind::ScriptState:
        play::room::apply_script_state(target, value.script_state.active,
                                       value.script_state.name,
                                       value.script_state.total_lines);

        break;

    case event_kind::ScriptLine: {
        const play::script_line staged =
            staged_script_line(directory, value.script_line);

        play::room::apply_script_line(target, staged);

        // A script line always rewrites the dialog, so it takes the subtitle
        // slot the same way a chat line does.
        cursor.dialog_time_ms = value.time_ms;
        break;
    }

    case event_kind::Item: {
        const std::uint32_t generation = target.dialog_generation;

        play::room::handle_item_event(target, net::item_event_from(value.item));

        // The room drops a Show aimed at another scene, which leaves the dialog
        // untouched and must not move the subtitle slot.
        if (target.dialog_generation != generation) {
            cursor.dialog_time_ms = value.time_ms;
        }

        break;
    }

    case event_kind::Unknown:
        break;

    case event_kind::VoiceStatus: {
        const int highest =
            static_cast<int>(net::voice_status_phase::Synthesizing);

        const int phase =
            std::clamp(static_cast<int>(value.status.phase), 0, highest);

        target.voice_status.speaker = value.status.speaker;
        target.voice_status.scene = value.status.scene;
        target.voice_status.phase = static_cast<net::voice_status_phase>(phase);
        break;
    }
    }
}

void replay_state::apply_events_up_to(play::room &target,
                                      const replay_source &source,
                                      std::uint64_t time_ms,
                                      replay_cursor &cursor) {
    cursor.next_event = std::min(cursor.next_event, source.events.size());

    while (cursor.next_event < source.events.size() &&
           source.events.at(cursor.next_event).time_ms <= time_ms) {
        const std::size_t index = cursor.next_event;

        replay_state::apply_event(target, source.events.at(index),
                                  source.characters, source.directory, cursor);

        cursor.next_event = index + 1;
    }
}

play::room replay_state::derive_room(const replay_source &source,
                                     std::optional<int> camera_scene,
                                     bool voice_synthesis,
                                     const replay_position &position,
                                     replay_cursor &cursor) {
    play::room target = base_room(source, position.history_revision_seed);
    cursor = replay_cursor{};

    if (camera_scene.has_value() &&
        static_cast<std::size_t>(*camera_scene) < source.map.scenes.size()) {
        target.listener_scene = camera_scene;
    }

    target.voice_synthesis = voice_synthesis;

    replay_state::apply_events_up_to(target, source, position.time_ms, cursor);
    target.notices.clear();
    return target;
}

std::uint32_t music_index_at(const replay_source &source,
                             std::uint64_t time_ms) {
    std::uint32_t index = net::no_music_index;

    for (const event &value : source.events) {
        if (value.time_ms > time_ms) {
            break;
        }

        if (value.kind == event_kind::Music) {
            index = value.music.index;
        }
    }

    return index;
}

std::vector<std::size_t> voices_at(const std::vector<event> &events,
                                   std::uint64_t time_ms) {
    std::vector<std::size_t> result;

    for (std::size_t index = 0; index < events.size(); ++index) {
        const event &value = events.at(index);

        if (value.kind != event_kind::Voice || time_ms < value.voice.start_ms) {
            continue;
        }

        if (time_ms - value.voice.start_ms < value.voice.duration_ms) {
            result.push_back(index);
        }
    }

    return result;
}

std::uint64_t seek_time_ms(const seek_target &target) {
    if (!(target.seconds > 0.0)) {
        return 0;
    }

    const double duration = static_cast<double>(target.duration_ms) / 1000.0;

    if (target.seconds >= duration) {
        return target.duration_ms;
    }

    return static_cast<std::uint64_t>(target.seconds * 1000.0);
}

engine::media::clip trim_voice(const engine::media::clip &clip,
                               std::uint64_t from_ms) {
    if (from_ms == 0 || clip.sample_rate <= 0) {
        return clip;
    }

    const auto rate = static_cast<std::uint64_t>(clip.sample_rate);

    const std::uint64_t frames =
        (from_ms / 1000 * rate) + (from_ms % 1000 * rate / 1000);

    if (frames >= clip.samples.size()) {
        return engine::media::clip{};
    }

    engine::media::clip result;
    result.sample_rate = clip.sample_rate;

    result.samples.assign(clip.samples.begin() +
                              static_cast<std::ptrdiff_t>(frames),
                          clip.samples.end());

    return result;
}
} // namespace manotete::game::recording
