#include <algorithm>
#include <cstdint>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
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
constexpr float moderation_notice_top_share = 0.38f;
constexpr float moderation_notice_height = 72.0f;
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

void draw_voice_status(core::state &game, frame_state &frame,
                       play_state &state) {
    const play::room &room = *core::active_play_room(game);
    const std::int32_t listener_scene = room.current_scene();

    const net::voice_status_phase phase =
        room.voice_status.scene == listener_scene
            ? room.voice_status.phase
            : net::voice_status_phase::Clear;

    const std::string_view desired = voice_status_label(phase);

    if (state.voice_status_swapping) {
        if (desired == state.voice_status_text) {
            state.voice_status_swapping = false;
        } else {
            state.voice_status_next = desired;
            state.voice_status.target = 0.0f;
            advance_fade(frame, state.voice_status);

            if (state.voice_status.current <= 0.0f) {
                state.voice_status_text = state.voice_status_next;
                state.voice_status_swapping = false;

                state.voice_status.target =
                    state.voice_status_text.empty() ? 0.0f : 1.0f;

                advance_fade(frame, state.voice_status);
            }

            return;
        }
    } else if (desired != state.voice_status_text) {
        if (state.voice_status.current > 0.0f) {
            state.voice_status_swapping = true;
            state.voice_status_next = desired;
            state.voice_status.target = 0.0f;
            advance_fade(frame, state.voice_status);

            return;
        }

        state.voice_status_text = desired;
    }

    state.voice_status.target = state.voice_status_text.empty() ? 0.0f : 1.0f;
    advance_fade(frame, state.voice_status);
}

void draw_voice_label(frame_state &frame, const play_state &state) {
    if (state.voice_status_text.empty() || state.voice_status.current <= 0.0f) {
        return;
    }

    text_style style;
    style.size = voice_label_size;

    const float height = frame.text->line_height(style);

    const rect dialog_box = play_dialogue_box(frame);

    const rect box{.x = dialog_box.x,
                   .y = dialog_box.y - play_dialogue_top_gap - height,
                   .w = dialog_box.w,
                   .h = height};

    label(
        frame, box, state.voice_status_text, voice_label_size,
        engine::ui::theme::secondary.scaled_alpha(state.voice_status.current));
}

void draw_moderation_notice(core::state &game, frame_state &frame,
                            play_state &state) {
    const play::room &room = *core::active_play_room(game);

    const bool active = !room.moderation_notice.empty() &&
                        static_cast<std::uint64_t>(SDL_GetTicks()) -
                                room.moderation_notice_ticks <
                            moderation_notice_hold_ms;

    if (active && state.moderation_notice_text != room.moderation_notice) {
        state.moderation_notice_text = room.moderation_notice;
    }

    state.moderation_notice.target = active ? 1.0f : 0.0f;
    advance_fade(frame, state.moderation_notice);

    if (state.moderation_notice.current <= 0.0f ||
        state.moderation_notice_text.empty()) {
        return;
    }

    const rect box{.x = 0.0f,
                   .y = static_cast<float>(frame.dp_height) *
                        moderation_notice_top_share,
                   .w = static_cast<float>(frame.dp_width),
                   .h = moderation_notice_height};

    text_style style;
    style.size = moderation_notice_size;
    style.face = engine::ui::font_face::Title;
    style.align = text_align::Center;
    style.line_height = moderation_notice_height;
    style.wrap = true;

    style.tint =
        engine::ui::theme::error.scaled_alpha(state.moderation_notice.current);

    frame.text->draw(*frame.draw, state.moderation_notice_text, box, style);
}
} // namespace

void draw_play_status(core::state &game, frame_state &frame,
                      play_state &state) {
    draw_voice_status(game, frame, state);
    draw_voice_label(frame, state);
    draw_moderation_notice(game, frame, state);
}
} // namespace manotete::game::ui
