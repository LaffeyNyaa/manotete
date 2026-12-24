#include "manotete/game/play/room.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room_history_internal.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/play/voice_rules.h"

namespace manotete::game::play {
namespace {
struct room_runtime_io {
    static void copy_runtime(player &target,
                             const std::vector<player> &old_players);
};

struct room_player_lookup {
    template <typename players_type>
    static auto find_player(players_type &players, std::uint32_t id);
};

bool member_of_shown(const room &target, const player &member) {
    const shown &group = target.shown;

    if (!group.active || member.info.scene != group.scene ||
        member.info.in_game == 0) {
        return false;
    }

    return room::group_key(member) == group.anchor;
}

/// Carries the animation and character state of an already-known member over
/// to its updated entry, and starts an expression cross-fade when the room
/// switched the expression of a member whose sprite can show it.
/// @param target Destination selected by the current layout or request.
/// @param old_players Read-only std::vector<player> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
void room_runtime_io::copy_runtime(player &target,
                                   const std::vector<player> &old_players) {
    for (const player &old : old_players) {
        if (old.info.id != target.info.id) {
            continue;
        }

        target.character = old.character;
        target.alpha = old.alpha;
        target.target_alpha = old.target_alpha;
        target.x = old.x;
        target.target_x = old.target_x;
        target.x_velocity = old.x_velocity;
        target.expression_fade = old.expression_fade;
        target.previous_expression = old.previous_expression;

        if (old.info.expression != target.info.expression &&
            target.character.loaded && !target.character.expressions.empty()) {
            target.previous_expression = old.info.expression;
            target.expression_fade = 0.0F;
        }

        return;
    }
}

std::optional<std::int32_t> local_scene_of(const std::vector<player> &members,
                                           std::uint32_t self_id) {
    for (const player &member : members) {
        if (member.info.id == self_id) {
            return member.info.scene >= 0
                       ? std::optional<std::int32_t>{member.info.scene}
                       : std::nullopt;
        }
    }

    return std::nullopt;
}

/// The scene one optional index addresses, null when the index is absent,
/// negative or past the map's scenes, so callers share one bounds check.
/// @param target Destination selected by the current layout or request.
/// @param scene_index Borrowed std::optional<std::int32_t> supplied by the
/// caller.
/// @return Borrowed result, or nullptr when none is available.
const scene *scene_at(const room &target,
                      std::optional<std::int32_t> scene_index) {
    if (!scene_index.has_value() || *scene_index < 0 ||
        std::cmp_greater_equal(*scene_index, target.map.scenes.size())) {
        return nullptr;
    }

    return &target.map.scenes.at(static_cast<std::size_t>(*scene_index));
}

/// The members the room no longer lists, moved out so the caller can fade them
/// without copying their sprite state.
/// @param target Destination selected by the current layout or request.
/// @param updated Read-only std::vector<player> borrowed for the call.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<player> removed_players(const room &target,
                                    const std::vector<player> &updated) {
    std::vector<player> removed;

    for (const player &old : target.players) {
        const auto kept =
            std::ranges::find(updated, old.info.id, [](const player &member) {
                return member.info.id;
            });

        if (kept == updated.end()) {
            removed.push_back(old);
        }
    }

    return removed;
}
} // namespace

bool listed(const player &member) {
    return member.info.joined != 0 && member.info.virtual_role == 0;
}

bool standing_counts(const net::message_player &presence) {
    return presence.in_game != 0 && presence.observer == 0;
}

std::uint32_t standing_anchor(const net::message_player &presence) {
    if (presence.stand != 0 && presence.stand != presence.id) {
        return presence.stand;
    }

    return presence.id;
}

std::size_t standing_group_size(std::span<const net::message_player> room,
                                std::uint32_t anchor, std::int32_t scene) {
    return static_cast<std::size_t>(std::ranges::count_if(
        room, [anchor, scene](const net::message_player &presence) {
            return standing_counts(presence) && presence.scene == scene &&
                   standing_anchor(presence) == anchor;
        }));
}

std::uint32_t standing_join_anchor(std::span<const net::message_player> room,
                                   const net::message_player &moving,
                                   const net::message_player &target,
                                   std::size_t limit) {
    if (!standing_counts(moving) || !standing_counts(target) ||
        target.scene != moving.scene) {
        return 0;
    }

    const std::uint32_t anchor = standing_anchor(target);

    if (standing_anchor(moving) == anchor) {
        return anchor;
    }

    if (standing_group_size(room, anchor, moving.scene) >= limit) {
        return 0;
    }

    return anchor;
}

std::uint32_t standing_leave_anchor(std::span<const net::message_player> room,
                                    const net::message_player &departing) {
    const std::uint32_t anchor = standing_anchor(departing);

    if (anchor != departing.id) {
        return 0;
    }

    std::uint32_t adopt = 0;

    for (const net::message_player &presence : room) {
        if (presence.id == departing.id || !standing_counts(presence) ||
            presence.scene != departing.scene ||
            standing_anchor(presence) != anchor) {
            continue;
        }

        if (adopt == 0 || presence.id < adopt) {
            adopt = presence.id;
        }
    }

    return adopt;
}

std::uint32_t standing_adopted(const net::message_player &companion,
                               std::uint32_t adopt) {
    return companion.id == adopt ? 0 : adopt;
}

template <typename players_type>
auto room_player_lookup::find_player(players_type &players, std::uint32_t id) {
    return std::ranges::find(
        players, id, [](const player &member) { return member.info.id; });
}

player *room::player_by_id(std::uint32_t id) {
    const auto found = room_player_lookup::find_player(players, id);
    return found == players.end() ? nullptr : &*found;
}

const player *room::player_by_id(std::uint32_t id) const {
    const auto found = room_player_lookup::find_player(players, id);
    return found == players.end() ? nullptr : &*found;
}

player *room::self() { return self_id == 0 ? nullptr : player_by_id(self_id); }

const player *room::self() const {
    return self_id == 0 ? nullptr : player_by_id(self_id);
}

std::optional<std::int32_t> room::current_scene() const {
    const player *local = self();

    if (local == nullptr) {
        return listener_scene;
    }

    // The wire snapshot carries -1 for a player in no scene.
    if (local->info.scene < 0) {
        return std::nullopt;
    }

    return local->info.scene;
}

std::uint32_t room::people_count() const {
    const auto count = std::ranges::count_if(players, listed);
    return static_cast<std::uint32_t>(count);
}

std::string_view room::scene_image(std::optional<int> scene_index) const {
    if (!scene_index.has_value() ||
        static_cast<std::size_t>(*scene_index) >= map.scenes.size()) {
        return {};
    }

    return map.scenes.at(static_cast<std::size_t>(*scene_index)).image;
}

std::uint32_t room::group_key(const player &member) {
    return standing_anchor(member.info);
}

bool room::same_group(const player &first, const player &second) {
    return group_key(first) == group_key(second);
}

std::size_t room::group_size(std::uint32_t key) const {
    return static_cast<std::size_t>(
        std::ranges::count_if(players, [key](const player &member) {
            return group_key(member) == key;
        }));
}

std::uint32_t room::cooldown_remaining(std::uint64_t now_ms) const {
    const std::optional<std::int32_t> scene = current_scene();

    if (!scene.has_value() || std::cmp_greater_equal(*scene, net::max_scenes)) {
        return 0;
    }

    const std::uint64_t until =
        cooldown_until.at(static_cast<std::size_t>(*scene));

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

bool audible(const room &target, std::optional<std::int32_t> source_scene,
             std::optional<std::int32_t> listener_scene) {
    if (!source_scene.has_value() || !listener_scene.has_value() ||
        source_scene == listener_scene) {
        return true;
    }

    const scene *source = scene_at(target, source_scene);
    const scene *listener = scene_at(target, listener_scene);

    if (source == nullptr || listener == nullptr) {
        return false;
    }

    const engine::media::voice_listener at_listener = {
        .position = listener->position,
        .yaw = 0.0F,
    };

    const engine::media::voice_gains gains =
        compute_voice_gains(source->position, at_listener, 1.0F);

    return gains.left > 0.0F || gains.right > 0.0F;
}

/// Whether a ceiling separates the two scenes, which makes an utterance
/// between them imperceptible: no audio, no dialog text, no history entry and
/// no notice, because a voice never carries between floors.
/// @param target Destination selected by the current layout or request.
/// @param source_scene Borrowed std::optional<std::int32_t> supplied by the
/// caller.
/// @param listener_scene Borrowed std::optional<std::int32_t> supplied by the
/// caller.
/// @return True when the operation succeeded; false on refusal or failure.
bool floor_separated(const room &target,
                     std::optional<std::int32_t> source_scene,
                     std::optional<std::int32_t> listener_scene) {
    if (!source_scene.has_value() || !listener_scene.has_value() ||
        source_scene == listener_scene) {
        return false;
    }

    const scene *source = scene_at(target, source_scene);
    const scene *listener = scene_at(target, listener_scene);

    if (source == nullptr || listener == nullptr) {
        return false;
    }

    return voice_floor_blocked(source->position, listener->position);
}

std::vector<player> room::apply_room_state(room &target,
                                           const net::message_room_state &state,
                                           bool playing) {
    target.room_name = std::string(net::wire_text(state.room_name));

    target.map_id = std::string(net::wire_text(state.map_id));

    target.map_name = std::string(net::wire_text(state.map_name));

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
        updated.at(index).info = state.players.at(index);
    }

    for (player &member : updated) {
        room_runtime_io::copy_runtime(member, target.players);
    }

    if (playing && !updated.empty()) {
        const std::optional<std::int32_t> local_scene =
            local_scene_of(updated, target.self_id);

        room::emit_room_notices(
            target, {.previous = target.players, .updated = updated},
            local_scene);
    }

    std::vector<player> removed = removed_players(target, updated);

    target.players = std::move(updated);
    return removed;
}

void room::handle_chat(room &target, std::uint32_t speaker,
                       std::string_view text, std::uint32_t utterance,
                       bool preset_voiced) {
    // Every incoming utterance is settled to the shape the room may hold
    // before it reaches the dialog, the history, a notice or a recording, so no
    // draw site has to defend against a split sequence or a control character.
    const std::string clean = sanitize_room_text(text);

    if (clean.empty()) {
        return;
    }

    player *source = target.player_by_id(speaker);

    if (source == nullptr) {
        return;
    }

    const std::optional<std::int32_t> listener_scene = target.current_scene();

    // The wire snapshot carries -1 for a player in no scene.
    std::optional<std::int32_t> source_scene;

    if (source->info.scene >= 0) {
        source_scene = source->info.scene;
    }

    if (floor_separated(target, source_scene, listener_scene)) {
        return;
    }

    const bool other_scene = source_scene != listener_scene;
    const bool heard = audible(target, source_scene, listener_scene);

    if (target.observer && !heard) {
        return;
    }

    const bool distant = other_scene && heard;

    const std::string speaker_name = player_name_of(*source);

    if (!distant) {
        target.dialog_speaker_name = speaker_name;
        target.dialog_color = player_color_of(*source);
        target.dialog_text = clean;
        ++target.dialog_generation;
        target.dialog_active = true;

        target.dialog_voice = utterance != 0;
        target.dialog_bot = source->info.bot != 0;
        target.dialog_preset_voiced = preset_voiced;
    }

    room::append_history(target, *source, clean, distant, utterance,
                         preset_voiced);

    if (distant) {
        room::speech_notice(target, speaker_name, clean);
    }

    if (!distant && listener_scene.has_value()) {
        target.shown = {
            .active = true,
            .anchor = room::group_key(*source),
            .scene = source_scene,
            .self_scene = listener_scene,
        };
    }
}

void room::apply_script_state(room &target, bool active, std::string_view name,
                              std::uint32_t total_lines) {
    target.script.active = active;
    target.script.name = sanitize_room_text(name);
    target.script.total_lines = total_lines;

    if (!active) {
        target.script.line = script_line{};
        // A script voice's status belongs to the playback, and its Clear
        // message can trail the end broadcast, so the state is dropped here
        // rather than left for a note that may never pass the client's
        // speaker check once the script is gone.
        target.voice_status = {};
    }
}

void room::update_sprite_targets(room &target) {
    const std::optional<std::int32_t> listener_scene = target.current_scene();

    if (target.shown.active && listener_scene.has_value() &&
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
        if (member.info.scene != target.shown.scene ||
            member.info.in_game == 0) {
            member.target_alpha = 0.0F;
            continue;
        }

        if (!member_of_shown(target, member)) {
            member.target_alpha = 0.0F;
            continue;
        }

        const float position = standing_x({.members = members, .slot = slot});

        if (member.alpha <= 0.05F) {
            member.x = position;
            member.x_velocity = 0.0F;
        }

        member.target_x = position;
        member.target_alpha = 1.0F;
        ++slot;
    }
}

void room::update_animations(room &target, float delta) {
    for (player &member : target.players) {
        const float alpha_step = delta * stage_motion::sprite_fade_rate;

        if (member.alpha < member.target_alpha) {
            member.alpha =
                SDL_min(member.target_alpha, member.alpha + alpha_step);
        } else if (member.alpha > member.target_alpha) {
            member.alpha =
                SDL_max(member.target_alpha, member.alpha - alpha_step);
        }

        member.x = engine::core::anim::spring_step(
            member.x, member.x_velocity, member.target_x,
            {.delta_time = delta, .omega = stage_motion::sprite_slide_omega});

        if (member.previous_expression) {
            member.expression_fade +=
                delta * stage_motion::sprite_expression_fade_rate;

            if (member.expression_fade >= 1.0F) {
                member.expression_fade = 1.0F;
                member.previous_expression.reset();
            }
        }
    }
}
} // namespace manotete::game::play
