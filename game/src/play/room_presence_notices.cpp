#include "manotete/game/play/room_presence_notices.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"

namespace manotete::game::play {
namespace {
std::string scene_name(const room &target, std::optional<std::int32_t> index) {
    if (!index.has_value() ||
        static_cast<std::size_t>(*index) >= target.map.scenes.size()) {
        return {};
    }

    return target.map.scenes.at(static_cast<std::size_t>(*index)).name;
}

const player *previous_member(std::span<const player> previous,
                              std::uint32_t id) {
    for (const player &candidate : previous) {
        if (candidate.info.id == id) {
            return &candidate;
        }
    }

    return nullptr;
}
} // namespace

std::string room_presence_notices::notice_name(const net::message_player &info,
                                               bool character) {
    if (character) {
        const std::string name{net::wire_text(info.character_name)};

        if (!name.empty()) {
            return name;
        }
    }

    return std::string(net::wire_text(info.nickname));
}

void room_presence_notices::update_member_notice(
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
} // namespace manotete::game::play
