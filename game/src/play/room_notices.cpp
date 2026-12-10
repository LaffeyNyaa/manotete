#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"

namespace manotete::game::play {
namespace {

constexpr std::size_t notice_queue_limit = 64;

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

/** The earlier entry of one member, or none when it just appeared: a member
    the previous state never held is a connection, not a move. */
const player *previous_member(const std::vector<player> &previous,
                              std::uint32_t id) {
    for (const player &candidate : previous) {
        if (candidate.info.id == id) {
            return &candidate;
        }
    }

    return nullptr;
}

bool present_in(const std::vector<player> &members, std::uint32_t id) {
    for (const player &member : members) {
        if (member.info.id == id) {
            return true;
        }
    }

    return false;
}

/** One member the room still lists: either it just connected, or it crossed
    into or out of the local scene, or nothing happened worth a notice. */
void update_member_notice(room &target, const player &member,
                          const std::vector<player> &previous,
                          std::int32_t local_scene) {
    const player *old = previous_member(previous, member.info.id);

    if (old == nullptr) {
        presence_notice(target, member.info,
                        engine::i18n::key::playNoticeConnected, false);

        return;
    }

    if (local_scene < 0 || member.info.in_game == 0) {
        return;
    }

    const bool now_local = member.info.scene == local_scene;

    const bool was_local =
        old->info.in_game != 0 && old->info.scene == local_scene;

    if (now_local && !was_local) {
        presence_notice(target, member.info,
                        engine::i18n::key::playNoticeArrived, true);

        return;
    }

    if (!was_local || now_local) {
        return;
    }

    const std::string destination = scene_name(target, member.info.scene);

    if (destination.empty()) {
        return;
    }

    const std::string name = notice_name(member.info, true);

    push_notice(target,
                engine::i18n::format(engine::i18n::key::playNoticeWentTo,
                                     name.c_str(), destination.c_str()));
}

} // namespace

void push_notice(room &target, std::string text) {
    notice event;
    event.generation = ++target.notice_generation;
    event.text = std::move(text);

    target.notices.push_back(std::move(event));

    if (target.notices.size() > notice_queue_limit) {
        target.notices.pop_front();
    }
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

        update_member_notice(target, member, previous, local_scene);
    }

    for (const player &old : previous) {
        if (old.info.id == target.self_id || old.info.virtual_role != 0 ||
            old.info.observer != 0) {
            continue;
        }

        if (present_in(updated, old.info.id)) {
            continue;
        }

        presence_notice(target, old.info,
                        engine::i18n::key::playNoticeDisconnected, false);
    }
}

} // namespace manotete::game::play
