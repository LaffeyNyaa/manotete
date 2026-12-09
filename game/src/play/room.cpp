#include "manotete/game/play/room.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"

namespace manotete::game::play {

namespace {

constexpr std::size_t notice_queue_limit = 64;

/** Memory-only cap on the local history panel: it trims only the oldest
    lines and is never synced whole, so it may run wider than what the server
    retains; `history_restore_limit` governs the networked restore count. */
constexpr std::size_t history_limit = 500;

/** A room seeds itself from the clock only when no caller carried a revision
    over, so two unrelated rooms never hand out the same revision. */
void bump_history_revision(room &target) {
    if (target.next_history_revision == 0) {
        target.next_history_revision = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
    }

    target.history_revision = target.next_history_revision++;
}

std::array<std::uint8_t, 3> player_color_of(const player &target) {
    if (!target.character.loaded ||
        target.character.id != target.info.character_id) {
        return {target.info.color[0], target.info.color[1],
                target.info.color[2]};
    }

    return target.character.color;
}

std::string player_name_of(const player &target) {
    if (!target.character.loaded ||
        target.character.id != target.info.character_id) {
        return std::string(
            net::wire_text(target.info.character_name, net::name_capacity));
    }

    return target.character.name;
}

void append_history(room &target, const player &speaker, std::string_view text,
                    bool distant, std::uint32_t utterance, bool preset_voiced) {
    if (text.empty()) {
        return;
    }

    const bool voiced = utterance != 0;

    if (!target.history.empty()) {
        history_line &last = target.history.back();

        if (last.speaker == speaker.info.id && last.distant == distant &&
            last.voiced == voiced && last.preset_voiced == preset_voiced &&
            last.text.size() + text.size() + 1 < net::chat_capacity) {
            last.text += '\n';
            last.text.append(text);

            if (voiced) {
                last.utterances.push_back(utterance);
                last.utterance_texts.emplace_back(text);
            }

            bump_history_revision(target);
            return;
        }
    }

    if (target.history.size() >= history_limit) {
        target.history.erase(target.history.begin());
    }

    history_line entry;
    entry.id = target.history_next_id++;
    entry.speaker = speaker.info.id;
    entry.name = player_name_of(speaker);
    entry.color = player_color_of(speaker);
    entry.text = std::string(text);
    entry.bot = speaker.info.bot != 0;
    entry.voiced = voiced;
    entry.preset_voiced = preset_voiced;
    entry.distant = distant;

    if (voiced) {
        entry.utterances.push_back(utterance);
        entry.utterance_texts.emplace_back(text);
    }

    target.history.push_back(std::move(entry));

    bump_history_revision(target);
}

bool member_of_shown(const room &target, const player &member) {
    const shown &group = target.shown;

    if (!group.active || member.info.scene != group.scene ||
        !member.info.in_game) {
        return false;
    }

    std::uint32_t key = 0;

    return target.group_key(member, &key) && key == group.anchor;
}

} // namespace

bool listed(const player &member) {
    return member.info.joined != 0 && member.info.virtual_role == 0;
}

player *room::player_by_id(std::uint32_t id) {
    for (player &member : players) {
        if (member.info.id == id) {
            return &member;
        }
    }

    return nullptr;
}

const player *room::player_by_id(std::uint32_t id) const {
    for (const player &member : players) {
        if (member.info.id == id) {
            return &member;
        }
    }

    return nullptr;
}

player *room::self() { return self_id == 0 ? nullptr : player_by_id(self_id); }

const player *room::self() const {
    return self_id == 0 ? nullptr : player_by_id(self_id);
}

std::int32_t room::current_scene() const {
    const player *local = self();
    return local != nullptr ? local->info.scene : listener_scene;
}

std::uint32_t room::people_count() const {
    std::uint32_t count = 0;

    for (const player &member : players) {
        if (listed(member)) {
            ++count;
        }
    }

    return count;
}

const char *room::scene_image(int scene_index) const {
    if (scene_index < 0 ||
        static_cast<std::size_t>(scene_index) >= map.scenes.size()) {
        return "";
    }

    return map.scenes[static_cast<std::size_t>(scene_index)].image.c_str();
}

bool room::group_key(const player &member, std::uint32_t *out_key) const {
    if (out_key == nullptr) {
        return false;
    }

    *out_key = member.info.stand != 0 && member.info.stand != member.info.id
                   ? member.info.stand
                   : member.info.id;

    return true;
}

bool room::same_group(const player &first, const player &second) const {
    std::uint32_t first_key = 0;
    std::uint32_t second_key = 0;

    if (!group_key(first, &first_key) || !group_key(second, &second_key)) {
        return false;
    }

    return first_key == second_key;
}

std::size_t room::group_size(std::uint32_t key) const {
    std::size_t count = 0;

    for (const player &member : players) {
        std::uint32_t member_key = 0;

        if (group_key(member, &member_key) && member_key == key) {
            ++count;
        }
    }

    return count;
}

std::uint32_t room::cooldown_remaining(std::uint64_t now_ms) const {
    const std::int32_t scene = current_scene();

    if (scene < 0 || static_cast<std::size_t>(scene) >= net::max_scenes) {
        return 0;
    }

    const std::uint64_t until = cooldown_until[static_cast<std::size_t>(scene)];

    if (until <= now_ms) {
        return 0;
    }

    return static_cast<std::uint32_t>(until - now_ms);
}

std::string player_name(const player &speaker) {
    return player_name_of(speaker);
}

std::array<std::uint8_t, 3> player_color(const player &speaker) {
    return player_color_of(speaker);
}

void push_notice(room &target, std::string text) {
    notice event;
    event.generation = ++target.notice_generation;
    event.text = std::move(text);

    target.notices.push_back(std::move(event));

    if (target.notices.size() > notice_queue_limit) {
        target.notices.pop_front();
    }
}

bool audible(const room &target, std::int32_t source_scene,
             std::int32_t listener_scene) {
    if (source_scene < 0 || listener_scene < 0 ||
        source_scene == listener_scene) {
        return true;
    }

    const std::size_t scene_count = target.map.scenes.size();

    if (static_cast<std::size_t>(source_scene) >= scene_count ||
        static_cast<std::size_t>(listener_scene) >= scene_count) {
        return false;
    }

    const scene &source =
        target.map.scenes[static_cast<std::size_t>(source_scene)];

    const scene &listener =
        target.map.scenes[static_cast<std::size_t>(listener_scene)];

    const engine::media::voice_gains gains = engine::media::compute_voice_gains(
        source.position, listener.position, 0.0f, 1.0f);

    return gains.left > 0.0f || gains.right > 0.0f;
}

/** Whether a ceiling separates the two scenes, which makes an utterance
    between them imperceptible: no audio, no dialog text, no history entry and
    no notice, because a voice never carries between floors. */
bool floor_separated(const room &target, std::int32_t source_scene,
                     std::int32_t listener_scene) {
    if (source_scene < 0 || listener_scene < 0 ||
        source_scene == listener_scene) {
        return false;
    }

    const std::size_t scene_count = target.map.scenes.size();

    if (static_cast<std::size_t>(source_scene) >= scene_count ||
        static_cast<std::size_t>(listener_scene) >= scene_count) {
        return false;
    }

    const scene &source =
        target.map.scenes[static_cast<std::size_t>(source_scene)];

    const scene &listener =
        target.map.scenes[static_cast<std::size_t>(listener_scene)];

    return engine::media::voice_floor_blocked(source.position,
                                              listener.position);
}

/** The name a notice uses: a character when the member plays one, the player
    itself before it picked one, so no notice ever appears without a name. */
std::string notice_name(const net::message_player &info, bool character) {
    if (character) {
        const std::string name{
            net::wire_text(info.character_name, net::name_capacity)};

        if (!name.empty()) {
            return name;
        }
    }

    return std::string(net::wire_text(info.nickname, net::name_capacity));
}

/** The display name of a scene, empty when the index names no scene of the
    loaded map; a move notice needs a destination, and naming none is better
    than naming a wrong one. */
std::string scene_name(const room &target, std::int32_t index) {
    if (index < 0 ||
        static_cast<std::size_t>(index) >= target.map.scenes.size()) {
        return {};
    }

    return target.map.scenes[static_cast<std::size_t>(index)].name;
}

void presence_notice(room &target, const net::message_player &info,
                     std::string_view key, bool character) {
    const std::string name = notice_name(info, character);

    push_notice(target, engine::i18n::format(key, name.c_str()));
}

void speech_notice(room &target, const std::string &name,
                   const std::string &text) {
    push_notice(target,
                engine::i18n::format(engine::i18n::key::playNoticeSpeech,
                                     name.c_str(), text.c_str()));
}

void emit_room_notices(room &target, const std::vector<player> &previous,
                       const std::vector<player> &updated,
                       std::int32_t local_scene) {
    /** The first state of a playback has no earlier one to compare against, so
        every recorded member would otherwise look like a fresh join. */
    if (previous.empty()) {
        return;
    }

    for (const player &member : updated) {
        if (member.info.id == target.self_id || member.info.virtual_role != 0 ||
            member.info.observer != 0) {
            continue;
        }

        const player *old = nullptr;

        for (const player &candidate : previous) {
            if (candidate.info.id == member.info.id) {
                old = &candidate;
                break;
            }
        }

        if (old == nullptr) {
            presence_notice(target, member.info,
                            engine::i18n::key::playNoticeConnected, false);

            continue;
        }

        if (local_scene < 0 || member.info.in_game == 0) {
            continue;
        }

        const bool now_local = member.info.scene == local_scene;

        const bool was_local =
            old->info.in_game != 0 && old->info.scene == local_scene;

        if (now_local && !was_local) {
            presence_notice(target, member.info,
                            engine::i18n::key::playNoticeArrived, true);
        } else if (was_local && !now_local) {
            const std::string destination =
                scene_name(target, member.info.scene);

            if (!destination.empty()) {
                const std::string name = notice_name(member.info, true);

                push_notice(target, engine::i18n::format(
                                        engine::i18n::key::playNoticeWentTo,
                                        name.c_str(), destination.c_str()));
            }
        }
    }

    for (const player &old : previous) {
        if (old.info.id == target.self_id || old.info.virtual_role != 0 ||
            old.info.observer != 0) {
            continue;
        }

        bool present = false;

        for (const player &member : updated) {
            if (member.info.id == old.info.id) {
                present = true;
                break;
            }
        }

        if (present) {
            continue;
        }

        presence_notice(target, old.info,
                        engine::i18n::key::playNoticeDisconnected, false);
    }
}

std::vector<player> apply_room_state(room &target,
                                     const net::message_room_state &state,
                                     bool playing) {
    target.room_name =
        std::string(net::wire_text(state.room_name, net::name_capacity));

    target.map_id = std::string(net::wire_text(state.map_id, net::id_capacity));

    target.map_name =
        std::string(net::wire_text(state.map_name, net::name_capacity));

    target.capacity = state.capacity;
    target.voice_synthesis = state.voice_synthesis != 0;
    target.voice_translation = state.voice_translation != 0;
    target.voice_online = state.voice_online != 0;
    target.voice_fish = state.voice_fish != 0;
    target.voice_tone = state.voice_tone != 0;

    const std::size_t count =
        SDL_min(static_cast<std::size_t>(state.count), net::max_players);

    std::vector<player> updated(count);

    for (std::size_t index = 0; index < count; ++index) {
        updated[index].info = state.players[index];
    }

    for (player &member : updated) {
        for (const player &old : target.players) {
            if (old.info.id != member.info.id) {
                continue;
            }

            member.character = old.character;
            member.alpha = old.alpha;
            member.target_alpha = old.target_alpha;
            member.x = old.x;
            member.target_x = old.target_x;
            member.x_velocity = old.x_velocity;
            member.expression_fade = old.expression_fade;
            member.previous_expression = old.previous_expression;
            member.previous_valid = old.previous_valid;

            if (old.info.expression != member.info.expression &&
                member.character.loaded &&
                !member.character.expressions.empty()) {
                member.previous_expression = old.info.expression;
                member.previous_valid = true;
                member.expression_fade = 0.0f;
            }

            break;
        }
    }

    if (playing) {
        std::int32_t local_scene = -1;

        for (const player &member : updated) {
            if (member.info.id == target.self_id) {
                local_scene = member.info.scene;
                break;
            }
        }

        if (!updated.empty()) {
            emit_room_notices(target, target.players, updated, local_scene);
        }
    }

    std::vector<player> removed;

    for (player &old : target.players) {
        bool kept = false;

        for (const player &member : updated) {
            if (member.info.id == old.info.id) {
                kept = true;
                break;
            }
        }

        if (!kept) {
            removed.push_back(std::move(old));
        }
    }

    target.players = std::move(updated);
    return removed;
}

void handle_chat(room &target, std::uint32_t speaker, std::string_view text,
                 std::uint32_t utterance, bool preset_voiced) {
    if (text.empty()) {
        return;
    }

    player *source = target.player_by_id(speaker);

    if (source == nullptr) {
        return;
    }

    const std::int32_t listener_scene = target.current_scene();

    if (floor_separated(target, source->info.scene, listener_scene)) {
        return;
    }

    const bool other_scene = source->info.scene != listener_scene;
    const bool heard = audible(target, source->info.scene, listener_scene);

    if (target.observer && !heard) {
        return;
    }

    const bool distant = other_scene && heard;

    const std::string speaker_name = player_name_of(*source);

    if (!distant) {
        target.dialog_speaker_name = speaker_name;
        target.dialog_color = player_color_of(*source);
        target.dialog_text = std::string(text);
        ++target.dialog_generation;
        target.dialog_active = true;

        target.dialog_voice = utterance != 0;
        target.dialog_bot = source->info.bot != 0;
        target.dialog_preset_voiced = preset_voiced;
    }

    append_history(target, *source, text, distant, utterance, preset_voiced);

    if (distant) {
        speech_notice(target, speaker_name, std::string(text));
    }

    if (!distant && listener_scene >= 0) {
        std::uint32_t key = 0;

        if (target.group_key(*source, &key)) {
            target.shown = {true, key, source->info.scene, listener_scene};
        }
    }
}

void handle_broadcast(room &target, std::string_view text) {
    if (text.empty()) {
        return;
    }

    /** A broadcast has no speaker, so the dialog shows bare text in every
        scene without an audibility check, and the standing group stays as the
        last utterance left it. */
    target.dialog_speaker_name.clear();

    target.dialog_color = {};
    target.dialog_text = std::string(text);
    ++target.dialog_generation;
    target.dialog_active = true;
    target.dialog_voice = false;
    target.dialog_bot = false;
    target.dialog_preset_voiced = false;

    if (target.history.size() >= history_limit) {
        target.history.erase(target.history.begin());
    }

    /** Each broadcast keeps its own history line: a merge would pretend a
        speaker repeated itself. */
    history_line entry;

    entry.id = target.history_next_id++;
    entry.text = std::string(text);
    target.history.push_back(std::move(entry));

    bump_history_revision(target);
}

void apply_script_state(room &target, bool active, std::string_view name,
                        std::uint32_t total_lines) {
    target.script.active = active;
    target.script.name = std::string(name);
    target.script.total_lines = total_lines;

    if (!active) {
        target.script.line = script_line{};
    }
}

void apply_script_line(room &target, const script_line &line) {
    target.script.line = line;
    target.script.total_lines = line.total_lines;
    ++target.script.line_generation;

    /** A script line carries its own speaker identity, so it shows in the
        dialog of every scene without an audibility check and never becomes a
        standing group: the cast the room draws is the script's own. */
    target.dialog_speaker_name = line.name;

    target.dialog_color = line.color;
    target.dialog_text = line.text;
    ++target.dialog_generation;
    target.dialog_active = true;
    target.dialog_voice = line.utterance != 0;
    target.dialog_bot = false;
    target.dialog_preset_voiced = line.preset_voiced;

    if (target.history.size() >= history_limit) {
        target.history.erase(target.history.begin());
    }

    history_line entry;

    entry.id = target.history_next_id++;
    entry.name = line.name;
    entry.color = line.color;
    entry.text = line.text;
    entry.voiced = line.voiced;

    entry.preset_voiced = line.preset_voiced;

    if (line.utterance != 0) {
        entry.utterances.push_back(line.utterance);
        entry.utterance_texts.push_back(line.text);
    }

    target.history.push_back(std::move(entry));

    bump_history_revision(target);
}

void restore_history(room &target, const net::message_history_line *lines,
                     std::size_t count) {
    bool changed = false;

    for (std::size_t index = 0; index < count; ++index) {
        const net::message_history_line &line = lines[index];

        const std::string text{net::wire_text(line.text, net::chat_capacity)};

        if (text.empty()) {
            continue;
        }

        const std::string name{net::wire_text(line.name, net::name_capacity)};
        const bool voiced = line.voiced != 0;
        const bool preset_voiced = line.preset_voiced != 0;

        if (!target.history.empty()) {
            history_line &last = target.history.back();

            if (last.name == name && last.bot == (line.bot != 0) &&
                last.voiced == voiced && last.preset_voiced == preset_voiced &&
                last.utterances.empty() &&
                last.text.size() + text.size() + 1 < net::chat_capacity) {
                last.text += '\n';
                last.text.append(text);
                changed = true;
                continue;
            }
        }

        if (target.history.size() >= history_limit) {
            target.history.erase(target.history.begin());
        }

        history_line entry;
        entry.id = target.history_next_id++;
        entry.name = name;
        entry.color = {line.color[0], line.color[1], line.color[2]};
        entry.text = text;
        entry.bot = line.bot != 0;
        entry.voiced = voiced;
        entry.preset_voiced = preset_voiced;
        target.history.push_back(std::move(entry));
        changed = true;
    }

    if (changed) {
        bump_history_revision(target);
    }
}

void update_sprite_targets(room &target) {
    const std::int32_t listener_scene = target.current_scene();

    if (target.shown.active && listener_scene >= 0 &&
        listener_scene != target.shown.self_scene) {
        target.shown.active = false;
    }

    std::size_t members = 0;

    for (const player &member : target.players) {
        if (member_of_shown(target, member)) {
            ++members;
        }
    }

    std::size_t slot = 0;

    for (player &member : target.players) {
        if (member.info.scene != target.shown.scene || !member.info.in_game) {
            member.target_alpha = 0.0f;
            continue;
        }

        if (!member_of_shown(target, member)) {
            member.target_alpha = 0.0f;
            continue;
        }

        const float position = standing_x(members, slot);

        if (member.alpha <= 0.05f) {
            member.x = position;
            member.x_velocity = 0.0f;
        }

        member.target_x = position;
        member.target_alpha = 1.0f;
        ++slot;
    }
}

void update_animations(room &target, float delta) {
    for (player &member : target.players) {
        const float alpha_step = delta * stage_motion::sprite_fade_rate;

        if (member.alpha < member.target_alpha) {
            member.alpha =
                SDL_min(member.target_alpha, member.alpha + alpha_step);
        } else if (member.alpha > member.target_alpha) {
            member.alpha =
                SDL_max(member.target_alpha, member.alpha - alpha_step);
        }

        const float omega = stage_motion::sprite_slide_omega;
        const float offset = member.x - member.target_x;
        const float decay = std::exp(-omega * delta);

        const float impulse = (member.x_velocity + omega * offset) * delta;

        member.x = member.target_x + (offset + impulse) * decay;
        member.x_velocity = (member.x_velocity - omega * impulse) * decay;

        if (std::fabs(member.x - member.target_x) < 0.0005f &&
            std::fabs(member.x_velocity) < 0.005f) {
            member.x = member.target_x;
            member.x_velocity = 0.0f;
        }

        if (member.previous_valid) {
            member.expression_fade +=
                delta * stage_motion::sprite_expression_fade_rate;

            if (member.expression_fade >= 1.0f) {
                member.expression_fade = 1.0f;
                member.previous_valid = false;
            }
        }
    }
}

} // namespace manotete::game::play
