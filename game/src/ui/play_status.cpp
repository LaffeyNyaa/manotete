#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::text_align;
using engine::ui::text_style;
constexpr std::uint64_t moderation_notice_hold_ms = 3200;
constexpr float moderation_notice_top_share = 0.38F;
constexpr float moderation_notice_height = 72.0F;
constexpr int moderation_notice_size = 56;
constexpr int voice_label_size = 15;

std::string_view voice_status_label(net::voice_status_phase phase) {
    switch (phase) {
    case net::voice_status_phase::Translating:
        return engine::i18n::tr(engine::i18n::key::playVoiceTranslating);
    case net::voice_status_phase::Synthesizing:
        return engine::i18n::tr(engine::i18n::key::playVoiceSynthesizing);
    default:
        return {};
    }
}
} // namespace

void play_view::draw_voice_status(core::game &game, frame &frame) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();
    const std::optional<std::int32_t> listener_scene = room.current_scene();

    const net::voice_status_phase phase =
        room.voice_status.scene == listener_scene
            ? room.voice_status.phase
            : net::voice_status_phase::Clear;

    const std::string_view desired = voice_status_label(phase);

    if (state.voice_status_swapping()) {
        if (desired == state.voice_status_text()) {
            state.voice_status_swapping() = false;
        } else {
            state.voice_status_next() = desired;
            state.voice_status().sync(false);
            screen_helpers::advance_fade(frame, state.voice_status());

            if (!state.voice_status().visible()) {
                state.voice_status_text() = state.voice_status_next();
                state.voice_status_swapping() = false;

                state.voice_status().sync(!state.voice_status_text().empty());

                screen_helpers::advance_fade(frame, state.voice_status());
            }

            return;
        }
    } else if (desired != state.voice_status_text()) {
        if (state.voice_status().visible()) {
            state.voice_status_swapping() = true;
            state.voice_status_next() = desired;
            state.voice_status().sync(false);
            screen_helpers::advance_fade(frame, state.voice_status());

            return;
        }

        state.voice_status_text() = desired;
    }

    state.voice_status().sync(!state.voice_status_text().empty());
    screen_helpers::advance_fade(frame, state.voice_status());
}

/// Draws the voice status line just above the dialog box and the moderation
/// notice over the upper third. The status line never swaps in place: the old
/// text fades out completely before the new one fades in, so a change from
/// `Translating` to `Synthesizing` reads as one line replacing another.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
void play_view::draw_play_status(core::game &game, frame &frame) {
    play_view &state = *this;
    state.draw_voice_status(game, frame);

    if (!state.voice_status_text().empty() && state.voice_status().visible()) {
        text_style style;
        style.size = voice_label_size;

        const float height = frame.surfaces().text().line_height(style);
        const rect dialog_box = play_dialogue_box(frame);

        screen_helpers::label(
            frame,
            {
                .x = dialog_box.x,
                .y = dialog_box.y - play_dialogue_top_gap - height,
                .w = dialog_box.w,
                .h = height,
            },
            state.voice_status_text(), voice_label_size,
            engine::ui::theme::secondary.scaled_alpha(
                state.voice_status().current));
    }

    state.draw_moderation_notice(game, frame);
}

void play_view::draw_moderation_notice(core::game &game, frame &frame) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();

    const bool active = !room.moderation_notice.empty() &&
                        static_cast<std::uint64_t>(SDL_GetTicks()) -
                                room.moderation_notice_ticks <
                            moderation_notice_hold_ms;

    if (active && state.moderation_notice_text() != room.moderation_notice) {
        state.moderation_notice_text() = room.moderation_notice;
    }

    state.moderation_notice().sync(active);
    screen_helpers::advance_fade(frame, state.moderation_notice());

    if (!state.moderation_notice().visible() ||
        state.moderation_notice_text().empty()) {
        return;
    }

    const rect box{
        .x = 0.0F,
        .y = static_cast<float>(frame.metrics().dp_height()) *
             moderation_notice_top_share,
        .w = static_cast<float>(frame.metrics().dp_width()),
        .h = moderation_notice_height,
    };

    text_style style;
    style.size = moderation_notice_size;
    style.face = engine::ui::font_face::Title;
    style.align = text_align::Center;
    style.line_height = moderation_notice_height;
    style.wrap = true;

    style.tint = engine::ui::theme::error.scaled_alpha(
        state.moderation_notice().current);

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 state.moderation_notice_text(), box, style);
}
} // namespace manotete::game::ui
