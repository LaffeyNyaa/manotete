#include "manotete/game/ui/play_option_rows.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::widget_key;

/// The character name a stand option shows, copied because the cached row must
/// stay valid after the session data behind it changes mid-fade.
/// @param player Player whose identity and permissions are checked.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string character_label(const play::player &player) {
    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return std::string(net::wire_text(player.info.character_name));
}
} // namespace

void play_option_rows::build_move(const play::room &room,
                                  std::vector<menu_option_row> &rows) {
    const std::optional<std::int32_t> scene = play::current_scene(room);

    if (scene.has_value() &&
        static_cast<std::size_t>(*scene) < room.map.scenes.size()) {
        const play::scene &entry =
            room.map.scenes.at(static_cast<std::size_t>(*scene));

        const std::size_t scene_count = room.map.scenes.size();

        auto valid =
            entry.adjacent | std::views::filter([scene_count](int target) {
                return target >= 0 && std::cmp_less(target, scene_count);
            });

        std::ranges::transform(
            valid, std::back_inserter(rows), [&room](const int target) {
                const auto index = static_cast<std::size_t>(target);

                return menu_option_row{
                    .label = std::string(room.map.scenes.at(index).name),
                    .id = widget_key("play-move-option", index),
                    .kind = menu_option_kind::Move,
                    .value = static_cast<std::uint32_t>(target),
                };
            });
    }

    if (rows.empty()) {
        rows.push_back({
            .label = std::string(
                engine::i18n::tr(engine::i18n::key::sceneNoAdjacent)),
            .id = widget_key("play-option-none"),
            .enabled = false,
        });
    }
}

void play_option_rows::build_stand(const play::room &room,
                                   std::vector<menu_option_row> &rows) {
    const play::player *self = room.self();

    if (self == nullptr) {
        rows.push_back({
            .label = std::string(
                engine::i18n::tr(engine::i18n::key::playNoCharacters)),
            .id = widget_key("play-option-none"),
            .enabled = false,
        });

        return;
    }

    const std::uint32_t self_key = play::room::group_key(*self);

    const bool alone = room.group_size(self_key) <= 1;

    rows.push_back({
        .label =
            std::string(engine::i18n::tr(engine::i18n::key::playStandAlone)),
        .id = widget_key("play-stand-option", 0),
        .kind = menu_option_kind::Stand,
        .enabled = !alone,
        .value = 0,
    });

    for (const play::player &player : room.players) {
        // An observer is invisible to everybody and stands nowhere, so a row
        // for it would carry an empty character name and lead to an empty
        // group.
        if (!play::standing_counts(player.info) ||
            player.info.id == self->info.id ||
            player.info.scene != self->info.scene) {
            continue;
        }

        const std::uint32_t key = play::room::group_key(player);

        if (room.group_size(key) >= 3) {
            continue;
        }

        rows.push_back({
            .label = character_label(player),
            .id = widget_key("play-stand-option", player.info.id),
            .kind = menu_option_kind::Stand,
            .enabled = !play::room::same_group(*self, player),
            .value = player.info.id,
        });
    }
}

void play_option_rows::build_expression(const play::room &room,
                                        std::vector<menu_option_row> &rows) {
    const play::player *self = room.self();

    if (self == nullptr || self->character.expressions.empty()) {
        rows.push_back({
            .label = std::string(
                engine::i18n::tr(engine::i18n::key::expressionNone)),
            .id = widget_key("play-option-none"),
            .enabled = false,
        });

        return;
    }

    const std::uint32_t active = play::current_expression(*self);

    std::ranges::transform(
        std::views::iota(std::size_t{0}, self->character.expressions.size()),
        std::back_inserter(rows), [self, active](std::size_t index) {
            return menu_option_row{
                .label = self->character.expressions.at(index).name,
                .id = widget_key("play-expression-option", index),
                .kind = menu_option_kind::Expression,
                .enabled = static_cast<std::uint32_t>(index) != active,
                .value = static_cast<std::uint32_t>(index),
            };
        });
}

void play_option_rows::build_preset(const play::room &room,
                                    std::vector<menu_option_row> &rows) {
    const play::player *self = room.self();

    if (self == nullptr) {
        return;
    }

    std::ranges::transform(
        std::views::iota(std::size_t{0}, self->character.presets.size()),
        std::back_inserter(rows), [self](std::size_t index) {
            return menu_option_row{
                .label = self->character.presets.at(index).name,
                .id = widget_key("play-preset-option", index),
                .kind = menu_option_kind::Preset,
                .value = static_cast<std::uint32_t>(index),
            };
        });
}

void play_option_rows::build_teleport(const play::room &room,
                                      std::vector<menu_option_row> &rows) {
    for (const play::player &player : room.players) {
        if (!play::standing_counts(player.info)) {
            continue;
        }

        const std::string character = character_label(player);

        const std::string_view player_label =
            player.info.virtual_role != 0
                ? engine::i18n::tr(engine::i18n::key::roleUnclaimed)
                : net::wire_text(player.info.nickname);

        rows.push_back({
            .label = engine::i18n::format(engine::i18n::key::playTeleportTarget,
                                          character, player_label),
            .id = widget_key("play-teleport-option", player.info.id),
            .kind = menu_option_kind::Teleport,
            .value = player.info.id,
        });
    }

    if (rows.empty()) {
        rows.push_back({
            .label = std::string(
                engine::i18n::tr(engine::i18n::key::playNoCharacters)),
            .id = widget_key("play-option-none"),
            .enabled = false,
        });
    }
}

void play_option_rows::build_tone(const play_view &state,
                                  std::vector<menu_option_row> &rows) {
    std::ranges::transform(
        std::views::iota(std::size_t{0}, data::tts_tone_values.size()),
        std::back_inserter(rows), [tone = state.tone()](std::size_t index) {
            const auto value = data::tts_tone_values.at(index);

            return menu_option_row{
                .label = std::string(data::tts_tone_label(value)),
                .id = widget_key("play-tone-option", index),
                .kind = menu_option_kind::Tone,
                .enabled = value != tone,
                .value = static_cast<std::uint32_t>(index),
            };
        });
}
} // namespace manotete::game::ui::detail
