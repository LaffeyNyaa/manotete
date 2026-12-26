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
#include "manotete/game/play/room_presence_notices.h"

namespace manotete::game::play {
using detail::room_presence_notices;

namespace {
constexpr std::size_t notice_queue_limit = 64;

bool present_in(std::span<const player> members, std::uint32_t id) {
    return std::ranges::any_of(
        members, [id](const player &member) { return member.info.id == id; });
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
    const std::string name =
        room_presence_notices::notice_name(info, character);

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

        room_presence_notices::update_member_notice(
            target, member, members.previous, local_scene);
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
