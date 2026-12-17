#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;

constexpr float option_height = 48.0F;
constexpr float option_pitch = 56.0F;
constexpr float option_margin = 8.0F;
constexpr float option_padding = 28.0F;
constexpr float option_label_padding = 24.0F;
constexpr float options_minimum_share = 0.32F;
constexpr float options_maximum_share = 0.60F;
constexpr float options_maximum_height_share = 0.68F;

/** The menu rows sit over the dimmed stage, so their faces stay see-through at
    a constant share; `style.alpha` keeps the whole panel's fade and multiplies
    on top of this. */
constexpr float option_face_alpha = 0.5F;

/** The character name a stand option shows, copied because the cached row
    must stay valid after the session data behind it changes mid-fade. */
std::string character_label(const play::player &player) {
    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return std::string(net::wire_text(player.info.character_name));
}

void build_move_rows(const play::room &room,
                     std::vector<menu_option_row> &rows) {
    const int scene = play::current_scene(room);

    if (scene >= 0 &&
        static_cast<std::size_t>(scene) < room.map.scenes.size()) {
        const play::scene &entry =
            room.map.scenes.at(static_cast<std::size_t>(scene));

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

void build_stand_rows(const play::room &room,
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
        /** An observer is invisible to everybody and stands nowhere, so a row
           for it would carry an empty character name and lead to an empty
           group. */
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

void build_expression_rows(const play::room &room,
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

/** The tone menu lists the selectable tones in `data::tts_tone_values`, with
    the tone the player already picked marked like the active expression. */
void build_tone_rows(const play_state &state,
                     std::vector<menu_option_row> &rows) {
    std::ranges::transform(
        std::views::iota(std::size_t{0}, data::tts_tone_values.size()),
        std::back_inserter(rows), [tone = state.tone](std::size_t index) {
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

/** The preset menu lists the local character's canned utterances in their
    configured order; one row sends that preset with its recorded voice. */
void build_preset_rows(const play::room &room,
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

/** The teleport menu lists every presence an observer can watch: played
    characters and the unplayed unique roles, each followed by its player. */
void build_teleport_rows(const play::room &room,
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

void activate_option(core::state &game, play_state &state,
                     const menu_option_row &row) {
    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !row.enabled) {
        return;
    }

    switch (row.kind) {
    case menu_option_kind::Move:
        driver->submit_move(static_cast<int>(row.value));
        break;
    case menu_option_kind::Stand:
        driver->submit_stand(row.value);
        break;
    case menu_option_kind::Expression:
        driver->submit_expression(row.value);
        break;
    case menu_option_kind::Tone:
        if (row.value < static_cast<std::uint32_t>(data::tts_tone::Count)) {
            state.tone = static_cast<data::tts_tone>(row.value);
        }

        break;
    case menu_option_kind::Preset:
        driver->submit_preset(static_cast<std::size_t>(row.value));
        break;
    case menu_option_kind::Teleport:
        driver->submit_teleport(row.value);
        break;
    default:
        break;
    }

    play::close_menus(state);
}

/** What activating a row does; the close row and the empty placeholders carry
    `None`, so they only close the menu. */
menu_option_kind open_menu_kind(const play_state &state) {
    if (state.expression_menu_open) {
        return menu_option_kind::Expression;
    }

    if (state.tone_menu_open) {
        return menu_option_kind::Tone;
    }

    if (state.preset_menu_open) {
        return menu_option_kind::Preset;
    }

    if (state.stand_menu_open) {
        return menu_option_kind::Stand;
    }

    if (state.teleport_menu_open) {
        return menu_option_kind::Teleport;
    }

    return state.move_menu_open ? menu_option_kind::Move
                                : menu_option_kind::None;
}

/** Captures the rows and the widest label once, so the option list keeps the
    options the player opened it with and never measures them again. */
void capture_rows(core::state &game, frame_state &frame, play_state &state,
                  menu_option_kind kind) {
    const play::room &room = *core::active_play_room(game);

    state.menu_rows.clear();

    switch (kind) {
    case menu_option_kind::Move:
        build_move_rows(room, state.menu_rows);
        break;
    case menu_option_kind::Stand:
        build_stand_rows(room, state.menu_rows);
        break;
    case menu_option_kind::Expression:
        build_expression_rows(room, state.menu_rows);
        break;
    case menu_option_kind::Tone:
        build_tone_rows(state, state.menu_rows);
        break;
    case menu_option_kind::Preset:
        build_preset_rows(room, state.menu_rows);
        break;
    case menu_option_kind::Teleport:
        build_teleport_rows(room, state.menu_rows);
        break;
    case menu_option_kind::None:
        break;
    }

    state.menu_rows.push_back({
        .label = std::string(engine::i18n::tr(engine::i18n::key::menuClose)),
        .id = widget_key("play-option-close"),
    });

    float widest = 0.0F;

    for (menu_option_row &row : state.menu_rows) {
        row.text_width = frame.text->measure(
            row.label, measure_style(engine::ui::theme::body_size));

        widest = std::max(widest, row.text_width);
    }

    state.menu_rows_width = widest;
}

void draw_options(core::state &game, frame_state &frame, play_state &state) {
    const menu_option_kind kind = open_menu_kind(state);

    /** A menu is built once and held until its fade ends so a scene change
        cannot swap the options under the player, but a HUD button closes the
        old menu and opens its own in the same frame: the list belongs to the
        kind the player asked for, and its offset to the kind that just left. */
    const bool fresh = kind != menu_option_kind::None &&
                       (state.menus.target == 0.0F || kind != state.menus_kind);

    if (kind != menu_option_kind::None) {
        state.menus_kind = kind;
    }

    if (fresh) {
        capture_rows(game, frame, state, kind);
        engine::ui::scroll_reset(frame, widget_key("play-options-scroll"));
    }

    state.menus.sync(kind != menu_option_kind::None);
    advance_fade(frame, state.menus);

    const float opacity = state.menus.alpha();

    if (opacity <= 0.0F) {
        state.menus_kind = menu_option_kind::None;
        state.menu_rows.clear();
        return;
    }

    const menu_option_kind shown_kind =
        kind != menu_option_kind::None ? kind : state.menus_kind;

    std::optional<input_block> guard;

    if (kind == menu_option_kind::None || opacity < 1.0F) {
        guard.emplace(frame);
    }

    frame.draw->fill(frame.viewport, play_overlay_dim.scaled_alpha(opacity));

    if (shown_kind == menu_option_kind::None) {
        return;
    }

    const std::vector<menu_option_row> &rows = state.menu_rows;

    const auto screen_width = static_cast<float>(frame.dp_width);
    const auto screen_height = static_cast<float>(frame.dp_height);

    const float width = std::clamp(state.menu_rows_width + option_padding,
                                   screen_width * options_minimum_share,
                                   screen_width * options_maximum_share);

    const float content_height = static_cast<float>(rows.size()) * option_pitch;

    const float height =
        std::min(content_height, screen_height * options_maximum_height_share);

    const rect container{
        .x = (screen_width - width) * 0.5F,
        .y = (screen_height - height) * 0.5F,
        .w = width,
        .h = height,
    };

    /** The rows keep only the width the bar leaves when the panel really
        scrolls, so its thumb never sits over the right end of a button that
        fills the panel, and a short list spends every dp on its labels. */
    const float row_width = engine::ui::widget_detail::scroll_content_width(
        container, content_height);

    const float label_width =
        row_width - (engine::ui::theme::stroke * 2.0F) - option_label_padding;

    const widget_id scroll_id = widget_key("play-options-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, container, content_height);

    float y = container.y + option_margin - offset;

    for (const menu_option_row &row : rows) {
        const rect box{
            .x = container.x,
            .y = y,
            .w = row_width,
            .h = option_height,
        };

        if (box.bottom() >= container.y && box.y <= container.bottom()) {
            button_style style;
            style.font_size = engine::ui::theme::body_size;
            style.disabled = !row.enabled;
            style.alpha = opacity;
            style.face_alpha = option_face_alpha;

            const std::string_view shown =
                row.text_width <= label_width
                    ? std::string_view(row.label)
                    : elided(frame, row.label, engine::ui::theme::body_size,
                             label_width, state.elided_label);

            if (engine::ui::button(frame, row.id, box, shown, style)) {
                activate_option(game, state, row);
            }
        }

        y += option_pitch;
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, container,
        {.content_height = content_height, .offset = offset}, opacity);
}
} // namespace

void draw_play_options(core::state &game, frame_state &frame,
                       play_state &state) {
    draw_options(game, frame, state);
}
} // namespace manotete::game::ui
