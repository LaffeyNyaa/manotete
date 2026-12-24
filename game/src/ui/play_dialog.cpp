#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/text_shadow.h"

namespace manotete::game::ui {
namespace {
struct play_dialog_local {
    static bool tone_available(core::game &game, const play::room &room);
    static bool preset_available(core::game &game, const play::room &room);

    static void draw_voice_notice(const play::room &room, frame &frame,
                                  const rect &content, float &text_bottom);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::text_style;
constexpr float dialog_padding_x = 22.0F;
constexpr float dialog_padding_top = 10.0F;
constexpr float dialog_padding_bottom = 16.0F;
constexpr float dialog_radius = 14.0F;
constexpr float speaker_height = 34.0F;
constexpr float voice_hint_height = 20.0F;
constexpr float chat_height = 38.0F;
constexpr float chat_gap = 8.0F;
constexpr float chat_margin = 10.0F;
constexpr float chat_padding = 8.0F;
constexpr float chat_minimum_width = 120.0F;
constexpr float expression_minimum = 112.0F;
constexpr float expression_maximum = 240.0F;
constexpr float tone_minimum = 96.0F;
constexpr float tone_maximum = 200.0F;
constexpr float send_minimum = 110.0F;

/// The dialog now floats over the stage, so its input-row buttons keep a
/// see-through face at a constant share while borders and labels stay solid.
constexpr float chat_face_alpha = 0.5F;

/// Whether the served speech model accepts a tone prompt for the local player.
/// The capability belongs to the room because the host checked the configured
/// model, while the player still needs a voice source that model accepts.
/// @param game Game services supplying state, settings and engine handles.
/// @param room Room state providing players, roles and history.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool play_dialog_local::tone_available(core::game &game,
                                       const play::room &room) {
    const play::driver *driver = game.active_play_driver();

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

    return assets::voice_source_available({
        .provider = room.voice_fish ? engine::online::fishaudio_provider_id
                                    : std::string_view{},

        .sample = sample,
        .reference_id = self->character.fish_audio_voice,
    });
}

/// Whether the local player can send a preset: the switch needs a played,
/// loaded character that carries presets, and a driver that sends room
/// messages, so observers and replays never show it.
/// @param game Game services supplying state, settings and engine handles.
/// @param room Room state providing players, roles and history.
/// @return True when the operation succeeded; false on refusal or failure.
bool play_dialog_local::preset_available(core::game &game,
                                         const play::room &room) {
    const play::driver *driver = game.active_play_driver();

    if (driver == nullptr || driver->observer_mode()) {
        return false;
    }

    const play::player *self = room.self();

    return self != nullptr && self->info.in_game != 0 &&
           self->character.loaded && !self->character.presets.empty();
}

/// The AI annotation shrinks the text area so it never covers the line.
/// @param room Room state providing players, roles and history.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param content Inner content rectangle, excluding panel padding.
/// @param text_bottom Scalar value in text bottom, in the units of the
/// surrounding layout.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_dialog_local::draw_voice_notice(const play::room &room, frame &frame,
                                          const rect &content,
                                          float &text_bottom) {
    if (!(room.dialog_bot || room.dialog_voice) || room.dialog_preset_voiced) {
        return;
    }

    const rect hint_box{
        .x = content.x,
        .y = text_bottom - voice_hint_height,
        .w = content.w,
        .h = voice_hint_height,
    };

    text_style hint_style;
    hint_style.size = 15;
    hint_style.tint = engine::ui::theme::secondary;
    hint_style.line_height = voice_hint_height;

    std::string_view notice =
        engine::i18n::tr(engine::i18n::key::playAiVoiceNotice);

    if (room.dialog_bot) {
        notice = engine::i18n::tr(room.dialog_voice
                                      ? engine::i18n::key::playAiTextVoiceNotice
                                      : engine::i18n::key::playAiTextNotice);
    }

    text_shadow_helpers::draw_text_shadow(frame, notice, hint_box, hint_style,
                                          dialogue_shadow_alpha_share);

    frame.surfaces().text().draw(frame.surfaces().draw(), notice, hint_box,
                                 hint_style);

    text_bottom = hint_box.y;
}

/// Measured chat row boxes and the label widths their elision needs.
/// Which of the optional chat row buttons the room can show.
/// A chat control's own room beyond its text: two strokes and the corner radius
/// on each side.
constexpr float chat_button_padding =
    (engine::ui::theme::stroke * 2.0F) + 24.0F;

/// The share of the row Send may claim on its own line: past it the field the
/// player aims at is too narrow to hit.
constexpr float chat_send_share = 0.42F;

/// How many gaps sit between the input and the controls on a single line.
/// @param plan Precomputed measurements reused by layout.
/// @return Computed value in the units of the surrounding layout.
float chat_row_gaps(const chat_row_measure &plan) {
    return (plan.has_preset ? 1.0F : 0.0F) + (plan.has_tone ? 1.0F : 0.0F) +
           2.0F;
}

/// The dp the controls and their gaps take beside the input, either at the
/// width they want or at the width they can be squeezed to.
/// @param plan Precomputed measurements reused by layout.
/// @param tight True to enable tight; false to leave it off.
/// @return Computed value in the units of the surrounding layout.
float chat_row_span(const chat_row_measure &plan, bool tight) {
    const float controls = (tight ? plan.preset_tight : plan.preset) +
                           (tight ? plan.tone_tight : plan.tone) +
                           (tight ? plan.expression_tight : plan.expression) +
                           (tight ? plan.send_tight : plan.send);

    return controls + (chat_gap * chat_row_gaps(plan));
}

/// The widths the controls keep while the input still reaches its minimum: the
/// second line only arrives once even the squeezed buttons leave the field too
/// narrow to aim at.
/// @param content Inner content rectangle, excluding panel padding.
/// @param plan Precomputed measurements reused by layout.
chat_row_widths chat_row_widths_for(const rect &content,
                                    const chat_row_measure &plan) {
    const float room = content.w - chat_minimum_width;

    if (room >= chat_row_span(plan, false)) {
        return {
            .preset = plan.preset,
            .tone = plan.tone,
            .expression = plan.expression,
            .send = plan.send,
        };
    }

    if (room >= chat_row_span(plan, true)) {
        return {
            .preset = plan.preset_tight,
            .tone = plan.tone_tight,
            .expression = plan.expression_tight,
            .send = plan.send_tight,
        };
    }

    return {.wrapped = true};
}

/// @param row Row rectangle in logical pixels.
void fill_chat_label_widths(chat_row &row) {
    row.preset_label = std::max(1.0F, row.preset.w - chat_button_padding);
    row.tone_label = std::max(1.0F, row.tone.w - chat_button_padding);

    row.expression_label =
        std::max(1.0F, row.expression.w - chat_button_padding);

    row.send_label = std::max(1.0F, row.send.w - chat_button_padding);
}

/// Lays the chat row out on two lines: Send shares the first with the input,
/// and the optional switches spread across the second.
/// @param content Inner content rectangle, excluding panel padding.
/// @param row_top Top edge of the row in logical pixels.
/// @param plan Precomputed measurements reused by layout.
chat_row layout_wrapped_chat_row(const rect &content, float row_top,
                                 const chat_row_measure &plan) {
    chat_row row{
        .preset_text = plan.preset_text,
        .tone_text = plan.tone_text,
        .expression_text = plan.expression_text,
        .send_text = plan.send_text,
    };

    const float send_width = std::max(
        plan.send_tight, std::min(plan.send, content.w * chat_send_share));

    row.send = {
        .x = content.right() - send_width,
        .y = row_top,
        .w = send_width,
        .h = chat_height,
    };

    row.input = {
        .x = content.x,
        .y = row_top,
        .w = std::max(1.0F, row.send.x - chat_gap - content.x),
        .h = chat_height,
    };

    const float second_top = row_top + chat_height + chat_gap;

    const float switches =
        (plan.has_preset ? 1.0F : 0.0F) + (plan.has_tone ? 1.0F : 0.0F) + 1.0F;

    const float spare =
        std::max(1.0F, content.w - (chat_gap * (switches - 1.0F)));

    const float wanted = plan.preset + plan.tone + plan.expression;
    const float scale = wanted > spare ? spare / wanted : 1.0F;
    float x = content.x;

    row.preset = {
        .x = x,
        .y = second_top,
        .w = plan.preset * scale,
        .h = chat_height,
    };

    if (plan.has_preset) {
        x = row.preset.right() + chat_gap;
    }

    row.tone = {
        .x = x,
        .y = second_top,
        .w = plan.tone * scale,
        .h = chat_height,
    };

    if (plan.has_tone) {
        x = row.tone.right() + chat_gap;
    }

    row.expression = {
        .x = x,
        .y = second_top,
        .w = plan.expression * scale,
        .h = chat_height,
    };

    fill_chat_label_widths(row);
    return row;
}

/// @param content Inner content rectangle, excluding panel padding.
/// @param row_top Top edge of the row in logical pixels.
/// @param plan Precomputed measurements reused by layout.
/// @param widths Read-only chat_row_widths borrowed for the call.
chat_row layout_single_chat_row(const rect &content, float row_top,
                                const chat_row_measure &plan,
                                const chat_row_widths &widths) {
    chat_row row{
        .preset_text = plan.preset_text,
        .tone_text = plan.tone_text,
        .expression_text = plan.expression_text,
        .send_text = plan.send_text,
    };

    row.input = {
        .x = content.x,
        .y = row_top,
        .w = content.w - (chat_gap * chat_row_gaps(plan)) - widths.preset -
             widths.tone - widths.expression - widths.send,
        .h = chat_height,
    };

    float x = row.input.right() + chat_gap;
    row.preset = {.x = x, .y = row_top, .w = widths.preset, .h = chat_height};

    if (plan.has_preset) {
        x = row.preset.right() + chat_gap;
    }

    row.tone = {.x = x, .y = row_top, .w = widths.tone, .h = chat_height};

    if (plan.has_tone) {
        x = row.tone.right() + chat_gap;
    }

    row.expression = {
        .x = x,
        .y = row_top,
        .w = widths.expression,
        .h = chat_height,
    };

    row.send = {
        .x = row.expression.right() + chat_gap,
        .y = row_top,
        .w = widths.send,
        .h = chat_height,
    };

    fill_chat_label_widths(row);
    return row;
}

/// Lays the chat row out from the widths the viewport afforded: one line beside
/// the input, or the input with Send and the switches below them, so no control
/// is ever pushed past the panel's edge or buried under the keyboard.
/// @param content Inner content rectangle, excluding panel padding.
/// @param row_top Top edge of the row in logical pixels.
/// @param plan Precomputed measurements reused by layout.
/// @param widths Read-only chat_row_widths borrowed for the call.
chat_row layout_chat_row(const rect &content, float row_top,
                         const chat_row_measure &plan,
                         const chat_row_widths &widths) {
    return widths.wrapped
               ? layout_wrapped_chat_row(content, row_top, plan)
               : layout_single_chat_row(content, row_top, plan, widths);
}
} // namespace

/// The expression switch label, built into the play state buffer so the
/// dialog does not allocate a string for it every frame.
/// @param game Game services supplying state, settings and engine handles.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
/// @throws std::bad_alloc when allocating state or buffers.
std::string_view play_view::self_expression_label(core::game &game) {
    play_view &state = *this;
    std::string &label = state.expression_label();

    label.assign(engine::i18n::tr(engine::i18n::key::playExpressionSwitch));

    const play::room *room = game.active_play_room();
    const play::driver *driver = game.active_play_driver();

    if (room == nullptr || driver == nullptr || driver->observer_mode()) {
        return label;
    }

    const play::player *self = room->self();

    if (self == nullptr || self->character.expressions.empty()) {
        return label;
    }

    const std::string &name =
        self->character.expressions
            .at(static_cast<std::size_t>(play::current_expression(*self)))
            .name;

    if (!name.empty()) {
        label = name;
    }

    return label;
}

/// The tone switch label, the chosen tone's name, built into the play state
/// buffer so the dialog does not allocate a string for it every frame.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
/// @throws std::bad_alloc when allocating state or buffers.
std::string_view play_view::self_tone_label() {
    play_view &state = *this;
    std::string &label = state.tone_label();
    label.assign(data::tts_tone_label(state.tone()));
    return label;
}

/// The speak button label, including the cooldown countdown, built into the
/// play state buffer so it is not formatted into a new string every frame.
/// @param game Game services supplying state, settings and engine handles.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
/// @throws std::bad_alloc when allocating, formatting or logging.
std::string_view play_view::send_label(core::game &game) {
    play_view &state = *this;
    std::string &label = state.send_label();

    label.assign(engine::i18n::tr(engine::i18n::key::playSpeak));

    const play::room *room = game.active_play_room();
    const play::driver *driver = game.active_play_driver();

    if (room == nullptr || driver == nullptr) {
        return label;
    }

    const std::uint32_t remaining =
        driver->cooldown_remaining(static_cast<std::uint64_t>(SDL_GetTicks()));

    if (remaining == 0) {
        return label;
    }

    label += engine::i18n::format(engine::i18n::key::playSpeakCooldown,
                                  static_cast<int>((remaining + 999) / 1000));

    return label;
}

/// Reboots the typewriter on every new line and clears it with the dialog.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param room Room state providing players, roles and history.
/// @param scroll_id Borrowed engine::ui::widget_id supplied by the caller.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::advance_dialog_type(frame &frame, const play::room &room,
                                    engine::ui::widget_id scroll_id) {
    play_view &state = *this;

    if (!room.dialog_active) {
        if (state.dialog_generation() != 0 ||
            state.dialog_typer().length != 0) {
            state.dialog_generation() = 0;
            state.dialog_typer().reset(0);
            frame.scrolling().scroll_reset(scroll_id);
        }

        return;
    }

    if (state.dialog_generation() != room.dialog_generation) {
        state.dialog_generation() = room.dialog_generation;
        state.dialog_typer().reset(engine::core::utf8_count(room.dialog_text));
        frame.scrolling().scroll_reset(scroll_id);
    }

    state.dialog_typer().advance(frame.metrics().dt());
}

/// The widths the controls keep on a single line, or the flag that says they
/// need a line of their own under the input.
/// Every chat control's text width, the width it wants and the width it can be
/// squeezed to, so a narrow viewport trades them without measuring again.
/// Measures the chat controls once for both the layout and their elision.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param controls Read-only chat_row_controls borrowed for the call.
/// @throws std::exception when a called operation fails or allocates.
chat_row_measure
play_view::measure_chat_row(core::game &game, frame &frame,
                            const chat_row_controls &controls) {
    play_view &state = *this;

    chat_row_measure plan{
        .has_tone = controls.tone,
        .has_preset = controls.preset,
    };

    const std::string_view expression_name = state.self_expression_label(game);

    plan.expression_text = frame.surfaces().text().measure(
        expression_name, measure_style(engine::ui::theme::body_size));

    plan.expression_tight = plan.expression_text + chat_button_padding;

    plan.expression = std::clamp(plan.expression_tight, expression_minimum,
                                 expression_maximum);

    const std::string_view speak = state.send_label(game);

    plan.send_text = frame.surfaces().text().measure(
        speak, measure_style(engine::ui::theme::body_size));

    plan.send_tight = plan.send_text + chat_button_padding;

    plan.send = std::max(send_minimum, plan.send_tight);

    if (controls.tone) {
        const std::string_view tone = state.self_tone_label();

        plan.tone_text = frame.surfaces().text().measure(
            tone, measure_style(engine::ui::theme::body_size));

        plan.tone_tight = plan.tone_text + chat_button_padding;

        plan.tone = std::clamp(plan.tone_tight, tone_minimum, tone_maximum);
    }

    if (controls.preset) {
        const std::string_view preset_label =
            engine::i18n::tr(engine::i18n::key::playPreset);

        plan.preset_text = frame.surfaces().text().measure(
            preset_label, measure_style(engine::ui::theme::body_size));

        plan.preset = plan.preset_text + chat_button_padding;

        plan.preset_tight = plan.preset;
    }

    return plan;
}

/// The Preset button opens the preset menu in place of the tone menu.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param row Row rectangle in logical pixels.
void play_view::draw_preset_button(frame &frame, const play::driver *driver,
                                   const chat_row &row) {
    play_view &state = *this;
    button_style preset_style;
    preset_style.font_size = engine::ui::theme::body_size;
    preset_style.face_alpha = chat_face_alpha;
    preset_style.disabled = driver == nullptr || !driver->can_speak();

    const std::string_view preset_label =
        engine::i18n::tr(engine::i18n::key::playPreset);

    const std::string_view preset_shown =
        row.preset_text <= row.preset_label
            ? preset_label
            : play_shared_helpers::elided(
                  frame, preset_label, engine::ui::theme::body_size,
                  row.preset_label, state.elided_label());

    if (frame.buttons().button(widget_key("play-preset"), row.preset,
                               preset_shown, preset_style)) {
        state.close_menus();
        state.preset_menu_open() = true;
    }
}

/// The tone switch opens the tone menu with an elided current tone.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param row Row rectangle in logical pixels.
void play_view::draw_tone_button(frame &frame, const chat_row &row) {
    play_view &state = *this;
    button_style tone_style;
    tone_style.font_size = engine::ui::theme::body_size;
    tone_style.face_alpha = chat_face_alpha;

    const std::string_view tone = state.tone_label();

    const std::string_view tone_shown =
        row.tone_text <= row.tone_label
            ? tone
            : play_shared_helpers::elided(frame, tone,
                                          engine::ui::theme::body_size,
                                          row.tone_label, state.elided_label());

    if (frame.buttons().button(widget_key("play-tone"), row.tone, tone_shown,
                               tone_style)) {
        state.close_menus();
        state.tone_menu_open() = true;
    }
}

/// The expression switch opens the expression menu with an elided label.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param row Row rectangle in logical pixels.
/// @throws std::exception when a called operation fails or allocates.
void play_view::draw_expression_button(core::game &game, frame &frame,
                                       const chat_row &row) {
    play_view &state = *this;
    const std::string_view expression_name = state.self_expression_label(game);

    button_style expression_style;
    expression_style.font_size = engine::ui::theme::body_size;
    expression_style.face_alpha = chat_face_alpha;

    const std::string_view expression_shown =
        row.expression_text <= row.expression_label
            ? expression_name
            : play_shared_helpers::elided(
                  frame, expression_name, engine::ui::theme::body_size,
                  row.expression_label, state.elided_label());

    if (frame.buttons().button(widget_key("play-expression"), row.expression,
                               expression_shown, expression_style)) {
        state.close_menus();
        state.expression_menu_open() = true;
    }
}

/// The send button stays disabled while the utterance cannot be spoken.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param row Row rectangle in logical pixels.
/// @throws std::exception when a called operation fails or allocates.
void play_view::draw_send_button(core::game &game, frame &frame,
                                 const play::driver *driver,
                                 const chat_row &row) {
    play_view &state = *this;
    const std::string_view speak = state.send_label(game);

    button_style speak_style;
    speak_style.primary = true;
    speak_style.face_alpha = chat_face_alpha;

    speak_style.disabled =
        state.chat().empty() ||
        engine::core::utf8_count(state.chat()) > play_chat_max_characters ||
        driver == nullptr || !driver->can_speak();

    const std::string_view speak_shown =
        row.send_text <= row.send_label
            ? speak
            : play_shared_helpers::elided(frame, speak,
                                          engine::ui::theme::body_size,
                                          row.send_label, state.elided_label());

    if (frame.buttons().button(widget_key("play-send"), row.send, speak_shown,
                               speak_style)) {
        state.send_play_chat(game);
    }
}

/// The style of the play dialogue box, keyed to the room's dialog colour.
/// @param room Room state providing players, roles and history.
dialogue_style play_dialogue_style(const play::room &room) {
    dialogue_style style;
    style.radius = dialog_radius;
    style.padding_x = dialog_padding_x;
    style.padding_top = dialog_padding_top;
    style.padding_bottom = dialog_padding_bottom;
    style.name_gap = 0.0F;
    style.name_height = speaker_height;
    style.name_size = 24;
    style.name_line_height = speaker_height;
    style.text_size = 20;
    style.text_line_height = 26.0F;
    style.scroll_gutter = engine::ui::widget_detail::scroll_gutter;

    const engine::ui::color speaker_tint{
        .r = room.dialog_color.at(0),
        .g = room.dialog_color.at(1),
        .b = room.dialog_color.at(2),
        .a = 255,
    };

    style.speaker_tint = speaker_tint;
    style.opacity = 1.0F;
    style.panel = false;
    style.text_shadow = true;
    return style;
}

void play_view::draw_chat_controls(core::game &game, frame &frame,
                                   const rect &content, float row_top,
                                   const chat_row_measure &plan,
                                   const chat_row_widths &widths,
                                   const chat_row_controls &controls) {
    play_view &state = *this;
    play::driver *driver = game.active_play_driver();
    const chat_row row = layout_chat_row(content, row_top, plan, widths);

    frame.text_fields().text_input(widget_key("play-chat"), row.input,
                                   state.chat(), 0);

    if (controls.preset) {
        state.draw_preset_button(frame, driver, row);
    }

    if (controls.tone) {
        state.draw_tone_button(frame, row);
    }

    state.draw_expression_button(game, frame, row);
    state.draw_send_button(game, frame, driver, row);
}

void play_view::draw_play_dialog(core::game &game, frame &frame) {
    play_view &state = *this;
    const play::room *room_ptr = game.active_play_room();

    if (room_ptr == nullptr) {
        return;
    }

    const play::room &room = *room_ptr;
    play::driver *driver = game.active_play_driver();
    const rect box = play_dialogue_box(frame);
    const dialogue_style style = play_dialogue_style(room);
    const rect content = dialogue_helpers::dialogue_panel(frame, box, style);

    // A playback hides every control a player could reach, so the dialog box
    // drops its input row exactly as it does for an observer.
    const bool observer =
        room.script.active || driver == nullptr || driver->observer_mode();

    const chat_row_controls controls{
        .tone = play_dialog_local::tone_available(game, room),
        .preset = play_dialog_local::preset_available(game, room),
    };

    if (!controls.tone) {
        state.tone() = data::tts_tone::Default;
        state.tone_menu_open() = false;
    }

    const chat_row_measure plan = state.measure_chat_row(game, frame, controls);
    const chat_row_widths widths = chat_row_widths_for(content, plan);

    // The dialog box keeps its fixed height, so a row that needs a second
    // line for the switches takes the dp out of the text rather than off the
    // screen.
    const float row_height =
        widths.wrapped ? (chat_height * 2.0F) + chat_gap : chat_height;

    const float text_area_bottom =
        observer ? content.bottom()
                 : content.bottom() -
                       (row_height + chat_padding + engine::ui::theme::stroke);

    float text_bottom = text_area_bottom - chat_margin;

    if (!observer) {
        frame.surfaces().draw().fill(
            {
                .x = content.x,
                .y = text_area_bottom,
                .w = content.w,
                .h = engine::ui::theme::stroke,
            },
            play_chat_divider);
    }

    play_dialog_local::draw_voice_notice(room, frame, content, text_bottom);

    const engine::ui::widget_id scroll_id =
        engine::ui::widget_key("play-dialog-scroll");

    state.advance_dialog_type(frame, room, scroll_id);

    const std::string_view speaker =
        room.dialog_active ? std::string_view(room.dialog_speaker_name)
                           : std::string_view{};

    const std::string_view utterance = room.dialog_active
                                           ? std::string_view(room.dialog_text)
                                           : std::string_view{};

    dialogue_helpers::dialogue_body(frame, content, text_bottom,
                                    {.speaker = speaker, .text = utterance},
                                    &state.dialog_typer(), style, scroll_id);

    if (observer) {
        return;
    }

    state.draw_chat_controls(game, frame, content,
                             text_area_bottom + engine::ui::theme::stroke +
                                 chat_padding,
                             plan, widths, controls);
}
} // namespace manotete::game::ui
