#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::text_style;

constexpr float dialog_padding_x = 22.0f;
constexpr float dialog_padding_top = 10.0f;
constexpr float dialog_padding_bottom = 16.0f;
constexpr float dialog_radius = 14.0f;
constexpr float speaker_height = 34.0f;
constexpr float voice_hint_height = 20.0f;
constexpr float chat_height = 38.0f;
constexpr float chat_gap = 8.0f;
constexpr float chat_margin = 10.0f;
constexpr float chat_padding = 8.0f;
constexpr float chat_minimum_width = 120.0f;
constexpr float expression_minimum = 112.0f;
constexpr float expression_maximum = 240.0f;
constexpr float tone_minimum = 96.0f;
constexpr float tone_maximum = 200.0f;
constexpr float send_minimum = 110.0f;
constexpr int chat_label_size = 18;

/** The expression switch label, built into the play state buffer so the
    dialog does not allocate a string for it every frame. */
const std::string &self_expression_label(core::state &game, play_state &state) {
    std::string &label = state.expression_label;

    label.assign(engine::i18n::tr(engine::i18n::key::playExpressionSwitch));

    const play::room *room = core::active_play_room(game);
    const play::driver *driver = core::active_play_driver(game);

    if (room == nullptr || driver == nullptr || driver->observer_mode()) {
        return label;
    }

    const play::player *self = room->self();

    if (self == nullptr || self->character.expressions.empty()) {
        return label;
    }

    const std::string &name = self->character
                                  .expressions[static_cast<std::size_t>(
                                      play::current_expression(*self))]
                                  .name;

    if (!name.empty()) {
        label = name;
    }

    return label;
}

/** Whether the served speech model accepts a tone prompt for the local player.
    The capability belongs to the room because the host checked the configured
    model, while the player still needs a voice source that model accepts. */
bool tone_available(core::state &game, const play::room &room) {
    const play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || driver->observer_mode() || !room.voice_tone) {
        return false;
    }

    const play::player *self = room.self();

    if (self == nullptr || self->info.in_game == 0) {
        return false;
    }

    const std::string &sample = self->character.voice.empty()
                                    ? self->character.voice_rel
                                    : self->character.voice;

    return assets::voice_source_available(
        {.provider = room.voice_fish ? engine::online::fishaudio_provider_id
                                     : std::string_view{},

         .sample = sample,
         .reference_id = self->character.fish_audio_voice});
}

/** Whether the local player can send a preset: the switch needs a played,
    loaded character that carries presets, and a driver that sends room
    messages, so observers and replays never show it. */
bool preset_available(core::state &game, const play::room &room) {
    const play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || driver->observer_mode()) {
        return false;
    }

    const play::player *self = room.self();

    return self != nullptr && self->info.in_game != 0 &&
           self->character.loaded && !self->character.presets.empty();
}

/** The tone switch label, the chosen tone's name, built into the play state
    buffer so the dialog does not allocate a string for it every frame. */
const std::string &self_tone_label(play_state &state) {
    std::string &label = state.tone_label;

    label.assign(data::tts_tone_label(state.tone));

    return label;
}

/** The speak button label, including the cooldown countdown, built into the
    play state buffer so it is not formatted into a new string every frame. */
const std::string &send_label(core::state &game, play_state &state) {
    std::string &label = state.send_label;

    label.assign(engine::i18n::tr(engine::i18n::key::playSpeak));

    const play::room *room = core::active_play_room(game);
    const play::driver *driver = core::active_play_driver(game);

    if (room == nullptr || driver == nullptr) {
        return label;
    }

    const std::uint32_t remaining =
        driver->cooldown_remaining(static_cast<std::uint64_t>(SDL_GetTicks()));

    if (remaining == 0) {
        return label;
    }

    std::array<char, 32> cooldown{};

    const std::string format{
        engine::i18n::tr(engine::i18n::key::playSpeakCooldown)};

    SDL_snprintf(cooldown.data(), cooldown.size(), format.c_str(),
                 static_cast<int>((remaining + 999) / 1000));

    label += cooldown.data();

    return label;
}
} // namespace

void draw_play_dialog(core::state &game, frame_state &frame,
                      play_state &state) {
    const play::room *room_ptr = core::active_play_room(game);

    if (room_ptr == nullptr) {
        return;
    }

    const play::room &room = *room_ptr;
    play::driver *driver = core::active_play_driver(game);

    const rect box = play_dialogue_box(frame);

    dialogue_style style;
    style.radius = dialog_radius;
    style.padding_x = dialog_padding_x;
    style.padding_top = dialog_padding_top;
    style.padding_bottom = dialog_padding_bottom;
    style.name_gap = 0.0f;
    style.name_height = speaker_height;
    style.name_size = 24;
    style.name_line_height = speaker_height;
    style.text_size = 20;
    style.text_line_height = 26.0f;
    style.scroll_gutter = engine::ui::widget_detail::scroll_gutter;
    style.fill = play_dialog_fill;
    style.border = engine::ui::theme::border;

    const engine::ui::color speaker_tint{.r = room.dialog_color[0],
                                         .g = room.dialog_color[1],
                                         .b = room.dialog_color[2],
                                         .a = 255};

    style.speaker_tint = speaker_tint;
    style.opacity = 1.0f;

    const rect content = dialogue_panel(frame, box, style);

    /** A playback hides every control a player could reach, so the dialog box
        drops its input row exactly as it does for an observer. */
    const bool observer =
        room.script.active || driver == nullptr || driver->observer_mode();

    const bool tone_control = tone_available(game, room);
    const bool preset_control = preset_available(game, room);

    if (!tone_control) {
        state.tone = data::tts_tone::Default;
        state.tone_menu_open = false;
    }

    const float text_area_bottom =
        observer ? content.bottom()
                 : content.bottom() -
                       (chat_height + chat_padding + engine::ui::theme::stroke);

    float text_bottom = text_area_bottom - chat_margin;

    if (!observer) {
        const float divider_y = text_area_bottom;

        frame.draw->fill({.x = content.x,
                          .y = divider_y,
                          .w = content.w,
                          .h = engine::ui::theme::stroke},
                         play_chat_divider);
    }

    if ((room.dialog_bot || room.dialog_voice) && !room.dialog_preset_voiced) {
        const rect hint_box{.x = content.x,
                            .y = text_bottom - voice_hint_height,
                            .w = content.w,
                            .h = voice_hint_height};

        text_style hint_style;
        hint_style.size = 15;
        hint_style.tint = engine::ui::theme::secondary;
        hint_style.line_height = voice_hint_height;

        std::string_view notice =
            engine::i18n::tr(engine::i18n::key::playAiVoiceNotice);

        if (room.dialog_bot) {
            notice = engine::i18n::tr(
                room.dialog_voice ? engine::i18n::key::playAiTextVoiceNotice
                                  : engine::i18n::key::playAiTextNotice);
        }

        frame.text->draw(*frame.draw, notice, hint_box, hint_style);

        text_bottom = hint_box.y;
    }

    const engine::ui::widget_id scroll_id =
        engine::ui::widget_key("play-dialog-scroll");

    if (!room.dialog_active) {
        if (state.dialog_generation != 0 || state.dialog_typer.length != 0) {
            state.dialog_generation = 0;
            state.dialog_typer.reset(0);
            frame.state(scroll_id).scroll = 0.0f;
            frame.state(scroll_id).scroll_shown = 0.0f;
        }
    } else {
        if (state.dialog_generation != room.dialog_generation) {
            state.dialog_generation = room.dialog_generation;

            state.dialog_typer.reset(
                play::utf8_count(room.dialog_text.c_str()));

            frame.state(scroll_id).scroll = 0.0f;
            frame.state(scroll_id).scroll_shown = 0.0f;
        }

        state.dialog_typer.advance(frame.dt);
    }

    const std::string_view speaker =
        room.dialog_active ? std::string_view(room.dialog_speaker_name)
                           : std::string_view{};

    const std::string_view utterance = room.dialog_active
                                           ? std::string_view(room.dialog_text)
                                           : std::string_view{};

    dialogue_body(frame, content, text_bottom, speaker, utterance,
                  &state.dialog_typer, style, scroll_id);

    if (observer) {
        return;
    }

    const float row_top =
        text_area_bottom + engine::ui::theme::stroke + chat_padding;

    const std::string &expression_label = self_expression_label(game, state);

    const float expression_text_width =
        frame.text->measure(expression_label, measure_style(chat_label_size));

    const float expression_width = std::clamp(
        expression_text_width + engine::ui::theme::stroke * 2.0f + 24.0f,
        expression_minimum, expression_maximum);

    const float expression_label_width =
        expression_width - engine::ui::theme::stroke * 2.0f - 24.0f;

    const std::string &speak = send_label(game, state);

    const float send_text_width =
        frame.text->measure(speak, measure_style(chat_label_size));

    const float send_width =
        std::max(send_minimum,
                 send_text_width + engine::ui::theme::stroke * 2.0f + 24.0f);

    const float send_label_width =
        send_width - engine::ui::theme::stroke * 2.0f - 24.0f;

    float tone_width = 0.0f;
    float tone_label_width = 0.0f;
    float tone_text_width = 0.0f;

    if (tone_control) {
        const std::string &tone = self_tone_label(state);

        tone_text_width =
            frame.text->measure(tone, measure_style(chat_label_size));

        tone_width = std::clamp(tone_text_width +
                                    engine::ui::theme::stroke * 2.0f + 24.0f,
                                tone_minimum, tone_maximum);

        tone_label_width =
            tone_width - engine::ui::theme::stroke * 2.0f - 24.0f;
    }

    const std::string_view preset_label =
        engine::i18n::tr(engine::i18n::key::playPreset);

    const float preset_text_width =
        preset_control
            ? frame.text->measure(preset_label, measure_style(chat_label_size))
            : 0.0f;

    const float preset_width =
        preset_control
            ? preset_text_width + engine::ui::theme::stroke * 2.0f + 24.0f
            : 0.0f;

    const float filled_gaps =
        (preset_control ? 1.0f : 0.0f) + (tone_control ? 1.0f : 0.0f) + 2.0f;

    const float input_width = std::max(
        chat_minimum_width, content.w - chat_gap * filled_gaps - preset_width -
                                tone_width - expression_width - send_width);

    const rect input_box{
        .x = content.x, .y = row_top, .w = input_width, .h = chat_height};

    float next_x = input_box.right() + chat_gap;

    const rect preset_box{
        .x = next_x, .y = row_top, .w = preset_width, .h = chat_height};

    if (preset_control) {
        next_x = preset_box.right() + chat_gap;
    }

    const rect tone_box{
        .x = next_x, .y = row_top, .w = tone_width, .h = chat_height};

    if (tone_control) {
        next_x = tone_box.right() + chat_gap;
    }

    const rect expression_box{
        .x = next_x, .y = row_top, .w = expression_width, .h = chat_height};

    const rect send_box{.x = expression_box.right() + chat_gap,
                        .y = row_top,
                        .w = send_width,
                        .h = chat_height};

    engine::ui::text_input(frame, widget_key("play-chat"), input_box,
                           state.chat, 0);

    if (preset_control) {
        button_style preset_style;
        preset_style.font_size = chat_label_size;
        preset_style.disabled = driver == nullptr || !driver->can_speak();

        if (engine::ui::button(frame, widget_key("play-preset"), preset_box,
                               preset_label, preset_style)) {
            play::close_menus(state);
            state.preset_menu_open = true;
        }
    }

    if (tone_control) {
        button_style tone_style;
        tone_style.font_size = chat_label_size;

        const std::string &tone = state.tone_label;

        const std::string_view tone_shown =
            tone_text_width <= tone_label_width
                ? std::string_view(tone)
                : elided(frame, tone, chat_label_size, tone_label_width,
                         state.elided_label);

        if (engine::ui::button(frame, widget_key("play-tone"), tone_box,
                               tone_shown, tone_style)) {
            play::close_menus(state);
            state.tone_menu_open = true;
        }
    }

    button_style expression_style;
    expression_style.font_size = chat_label_size;

    const std::string_view expression_shown =
        expression_text_width <= expression_label_width
            ? std::string_view(expression_label)
            : elided(frame, expression_label, chat_label_size,
                     expression_label_width, state.elided_label);

    if (engine::ui::button(frame, widget_key("play-expression"), expression_box,
                           expression_shown, expression_style)) {
        play::close_menus(state);
        state.expression_menu_open = true;
    }

    button_style speak_style;
    speak_style.primary = true;

    speak_style.disabled =
        state.chat.empty() ||
        play::utf8_count(state.chat.c_str()) > play_chat_max_characters ||
        driver == nullptr || !driver->can_speak();

    const std::string_view speak_shown =
        send_text_width <= send_label_width
            ? std::string_view(speak)
            : elided(frame, speak, chat_label_size, send_label_width,
                     state.elided_label);

    if (engine::ui::button(frame, widget_key("play-send"), send_box,
                           speak_shown, speak_style)) {
        send_play_chat(game, state);
    }
}
} // namespace manotete::game::ui
