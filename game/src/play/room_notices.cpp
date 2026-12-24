#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"

namespace manotete::game::play {
namespace {
struct room_notices_io {
    static void update_member_notice(room &target, const player &speaker,
                                     std::span<const player> members,
                                     std::optional<std::int32_t> local_scene);
};

constexpr std::size_t notice_queue_limit = 64;

/// The name a notice uses: a character when the member plays one, the player
/// itself before it picked one, so no notice ever appears without a name.
/// @param info Read-only net::message_player borrowed for the call.
/// @param character True to enable character; false to leave it off.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string notice_name(const net::message_player &info, bool character) {
    if (character) {
        const std::string name{net::wire_text(info.character_name)};

        if (!name.empty()) {
            return name;
        }
    }

    return std::string(net::wire_text(info.nickname));
}

/// The display name of a scene, empty when the index names no scene of the
/// loaded map; a move notice needs a destination, and naming none is better
/// than naming a wrong one.
/// @param target Destination selected by the current layout or request.
/// @param index Zero-based index into the surrounding list.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string scene_name(const room &target, std::optional<std::int32_t> index) {
    if (!index.has_value() ||
        static_cast<std::size_t>(*index) >= target.map.scenes.size()) {
        return {};
    }

    return target.map.scenes.at(static_cast<std::size_t>(*index)).name;
}

/// The earlier entry of one member, or none when it just appeared: a member
/// the previous state never held is a connection, not a move.
/// @param previous Borrowed non-owning view of the caller's elements.
/// @param id Widget identifier carrying pressed state across frames.
/// @return Borrowed result, or nullptr when none is available.
const player *previous_member(std::span<const player> previous,
                              std::uint32_t id) {
    for (const player &candidate : previous) {
        if (candidate.info.id == id) {
            return &candidate;
        }
    }

    return nullptr;
}

bool present_in(std::span<const player> members, std::uint32_t id) {
    return std::ranges::any_of(
        members, [id](const player &member) { return member.info.id == id; });
}

/// One member the room still lists: either it just connected, or it crossed
/// into or out of the local scene, or nothing happened worth a notice.
/// @param target Destination selected by the current layout or request.
/// @param speaker Localized speaker name, empty when no caption is shown.
/// @param members Borrowed non-owning view of the caller's elements.
/// @param local_scene Borrowed std::optional<std::int32_t> supplied by the
/// caller.
/// @throws std::bad_alloc when allocating state or buffers.
void room_notices_io::update_member_notice(
    room &target, const player &speaker, std::span<const player> members,
    std::optional<std::int32_t> local_scene) {
    const player *old = previous_member(members, speaker.info.id);

    if (old == nullptr) {
        room::presence_notice(target, speaker.info,
                              engine::i18n::key::playNoticeConnected, false);

        return;
    }

    if (!local_scene.has_value() || speaker.info.in_game == 0) {
        return;
    }

    const bool now_local = speaker.info.scene == *local_scene;

    const bool was_local =
        old->info.in_game != 0 && old->info.scene == *local_scene;

    if (now_local && !was_local) {
        room::presence_notice(target, speaker.info,
                              engine::i18n::key::playNoticeArrived, true);

        return;
    }

    if (!was_local || now_local) {
        return;
    }

    const std::string destination =
        scene_name(target, speaker.info.scene >= 0
                               ? std::optional<std::int32_t>{speaker.info.scene}
                               : std::nullopt);

    if (destination.empty()) {
        return;
    }

    const std::string name = notice_name(speaker.info, true);

    room::push_notice(target,
                      engine::i18n::format(engine::i18n::key::playNoticeWentTo,
                                           name.c_str(), destination.c_str()));
}
} // namespace

void room::push_notice(room &target, std::string text) {
    notice event;
    event.generation = ++target.notice_generation;
    event.text = std::move(text);

    target.notices.push_back(std::move(event));

    if (target.notices.size() > notice_queue_limit) {
        target.notices.erase(target.notices.begin());
    }
}

void room::presence_notice(room &target, const net::message_player &info,
                           std::string_view key, bool character) {
    const std::string name = notice_name(info, character);
    room::push_notice(target, engine::i18n::format(key, name.c_str()));
}

void room::speech_notice(room &target, std::string_view name,
                         std::string_view text) {
    const std::string message =
        engine::i18n::format(engine::i18n::key::playNoticeSpeech, name, text);

    room::push_notice(target, message);
}

void room::emit_room_notices(room &target, const room_member_lists &members,
                             std::optional<std::int32_t> local_scene) {
    // The first state of a playback has no earlier one to compare against, so
    // every recorded member would otherwise look like a fresh join.
    if (members.previous.empty()) {
        return;
    }

    for (const player &member : members.updated) {
        if (member.info.id == target.self_id || member.info.virtual_role != 0 ||
            member.info.observer != 0) {
            continue;
        }

        room_notices_io::update_member_notice(target, member, members.previous,
                                              local_scene);
    }

    for (const player &old : members.previous) {
        if (old.info.id == target.self_id || old.info.virtual_role != 0 ||
            old.info.observer != 0) {
            continue;
        }

        if (present_in(members.updated, old.info.id)) {
            continue;
        }

        room::presence_notice(target, old.info,
                              engine::i18n::key::playNoticeDisconnected, false);
    }
}
} // namespace manotete::game::play
