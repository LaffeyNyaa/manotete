#include "mano/game/ui/screens.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/net/protocol.h"
#include "mano/game/play/driver.h"
#include "mano/game/play/rules.h"
#include "mano/game/ui/dialogue.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"

#include "play_shared.h"

namespace mano::game::ui {

namespace {

using engine::ui::button_style;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float hud_side = 24.0f;
constexpr float hud_top = 18.0f;
constexpr float hud_height = 34.0f;
constexpr float hud_gap = 8.0f;
constexpr float hud_action_gap = 6.0f;
constexpr float hud_top_minimum = 124.0f;
constexpr float hud_action_minimum = 100.0f;
constexpr int hud_size = 16;

constexpr float text_shadow_offset = 1.0f;

/** The clock is read, not read as prose, so its shadow can stay subtle and
    only lift the digits off bright footage. */
constexpr float time_shadow_alpha = 0.55f;

constexpr float dialog_padding_x = 22.0f;
constexpr float dialog_padding_top = 10.0f;
constexpr float dialog_padding_bottom = 16.0f;
constexpr float dialog_radius = 14.0f;
constexpr float dialog_scroll_gutter = 10.0f;
constexpr float speaker_height = 34.0f;
constexpr float voice_hint_height = 20.0f;
constexpr float chat_height = 38.0f;
constexpr float chat_gap = 8.0f;
constexpr float chat_margin = 10.0f;
constexpr float chat_padding = 8.0f;
constexpr float chat_minimum_width = 120.0f;
constexpr float expression_minimum = 112.0f;
constexpr float expression_maximum = 240.0f;
constexpr float send_minimum = 110.0f;

constexpr float option_height = 48.0f;
constexpr float option_pitch = 56.0f;
constexpr float option_margin = 8.0f;
constexpr float option_padding = 28.0f;
constexpr float options_minimum_share = 0.32f;
constexpr float options_maximum_share = 0.60f;
constexpr float options_maximum_height_share = 0.68f;

constexpr std::uint64_t moderation_notice_hold_ms = 3200;

text_style measure_style(int size) {
    text_style style;
    style.size = size;

    return style;
}

/** Writes the shortened text into `out` and returns the view to draw, so a
    label that already fits is not rebuilt into a fresh string every frame. */
std::string_view elided(frame_state &frame, std::string_view text, int size,
                        float width, std::string &out) {
    frame.text->elide(text, measure_style(size), width, out);

    return out;
}

engine::ui::button_style hud_button_style() {
    button_style style;
    style.font_size = hud_size;

    return style;
}

/** Paints the black offset copy that shadows the line drawn after it, so a
    readout stays readable over bright footage. The copy reuses the caller's box
    and style, so its glyphs land on the same pixels as the line's. */
void draw_text_shadow(frame_state &frame, std::string_view text,
                      const rect &box, const text_style &style, float alpha) {
    text_style shadow = style;
    shadow.tint = engine::ui::theme::backdrop.scaled_alpha(alpha);

    const rect offset{box.x + text_shadow_offset, box.y + text_shadow_offset,
                      box.w, box.h};

    frame.text->draw(*frame.draw, text, offset, shadow);
}

/** The expression switch label, built into the play state buffer so the
    dialog does not allocate a string for it every frame. */
const std::string &self_expression_label(core::state &game, play_state &state) {
    std::string &label = state.expression_label;

    label.assign(engine::i18n::tr(engine::i18n::key::playExpressionSwitch));

    const play::room *room = core::active_play_room(game);

    if (room == nullptr || core::active_play_driver(game)->observer_mode()) {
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

/** The speak button label, including the cooldown countdown, built into the
    play state buffer so it is not formatted into a new string every frame. */
const std::string &send_label(core::state &game, play_state &state) {
    std::string &label = state.send_label;

    label.assign(engine::i18n::tr(engine::i18n::key::playSpeak));

    const play::room *room = core::active_play_room(game);

    if (room == nullptr) {
        return label;
    }

    const std::uint32_t remaining =
        core::active_play_driver(game)->cooldown_remaining(
            static_cast<std::uint64_t>(SDL_GetTicks()));

    if (remaining == 0) {
        return label;
    }

    char cooldown[32] = {};

    SDL_snprintf(cooldown, sizeof(cooldown),
                 engine::i18n::tr(engine::i18n::key::playSpeakCooldown).data(),
                 static_cast<int>((remaining + 999) / 1000));

    label += cooldown;

    return label;
}

void draw_hud(core::state &game, frame_state &frame, play_state &state) {
    const bool replay = game.playback != nullptr;
    const bool observer = core::active_play_driver(game)->observer_mode();

    const std::string_view back =
        engine::i18n::tr(replay ? engine::i18n::key::commonBack
                                : engine::i18n::key::commonBackToMenu);

    const std::string_view admin =
        engine::i18n::tr(engine::i18n::key::adminPanel);

    const float back_width =
        std::max(hud_top_minimum, button_width(frame, back, hud_size));

    const rect back_box{hud_side, hud_top, back_width, hud_height};

    if (engine::ui::button(frame, widget_key("play-back"), back_box, back,
                           hud_button_style())) {
        play::close_menus(state);
        game.return_menu_confirm_open = true;
        return;
    }

    if (core::active_play_driver(game)->admin_available()) {
        const float admin_width =
            std::max(hud_top_minimum, button_width(frame, admin, hud_size));

        const rect admin_box{back_box.right() + hud_gap, hud_top, admin_width,
                             hud_height};

        if (engine::ui::button(frame, widget_key("play-admin"), admin_box,
                               admin, hud_button_style())) {
            play::close_menus(state);
            state.admin_open = true;
        }
    }

    enum class action_kind {
        Server,
        Characters,
        History,
        Stand,
        Teleport,
        Move
    };

    struct hud_action {
        action_kind kind;
        const char *id;
        std::string_view key;
    };

    const std::array<hud_action, 5> actions = {
        hud_action{action_kind::Server, "play-server",
                   engine::i18n::key::playButtonServer},

        hud_action{action_kind::Characters, "play-characters",
                   engine::i18n::key::playButtonCharacters},

        hud_action{action_kind::History, "play-history",
                   engine::i18n::key::playButtonHistory},

        observer ? hud_action{action_kind::Teleport, "play-teleport",
                              engine::i18n::key::playButtonTeleport}

                 : hud_action{action_kind::Stand, "play-stand",
                              engine::i18n::key::playButtonStanding},

        hud_action{action_kind::Move, "play-move",
                   engine::i18n::key::playButtonMove}};

    std::array<float, std::size(actions)> widths{};

    float total = hud_action_gap * static_cast<float>(std::size(actions) - 1);

    for (std::size_t index = 0; index < std::size(actions); ++index) {
        widths[index] =
            std::max(hud_action_minimum,
                     button_width(frame, engine::i18n::tr(actions[index].key),
                                  hud_size));

        total += widths[index];
    }

    const rect dialog_box = play_dialogue_box(frame);

    float x = dialog_box.right() - total;

    const float y = dialog_box.y - play_dialogue_top_gap - hud_height;

    for (std::size_t index = 0; index < std::size(actions); ++index) {
        const hud_action &action = actions[index];
        const rect box{x, y, widths[index], hud_height};

        if (engine::ui::button(frame, widget_key(action.id), box,
                               engine::i18n::tr(action.key),
                               hud_button_style())) {
            play::close_menus(state);

            switch (action.kind) {
            case action_kind::Server:
                state.server_open = true;
                break;
            case action_kind::Characters:
                state.characters_open = true;
                break;
            case action_kind::History:
                state.history_open = true;
                break;
            case action_kind::Stand:
                state.stand_menu_open = true;
                break;
            case action_kind::Teleport:
                state.teleport_menu_open = true;
                break;
            case action_kind::Move:
                state.move_menu_open = true;
                break;
            }
        }

        x += widths[index] + hud_action_gap;
    }

    if (game.playback == nullptr) {
        return;
    }

    const float timeline_row_height = 30.0f;
    const float timeline_top = y - hud_gap - timeline_row_height;

    const rect row{dialog_box.x, timeline_top, dialog_box.w,
                   timeline_row_height};

    const std::string_view pause_label =
        game.play_paused ? engine::i18n::tr(engine::i18n::key::playButtonResume)
                         : engine::i18n::tr(engine::i18n::key::playButtonPause);

    const float pause_width = std::max(
        timeline_row_height * 2.0f, button_width(frame, pause_label, hud_size));

    button_style pause_style;
    pause_style.font_size = hud_size;

    if (engine::ui::button(frame, widget_key("play-pause"),
                           {row.x, row.y, pause_width, row.h}, pause_label,

                           pause_style)) {
        core::request_replay_pause_toggle(game);
    }

    const float time_width = 150.0f;

    const rect bar{
        row.x + pause_width + hud_gap, row.y + row.h * 0.5f - 4.0f,
        std::max(1.0f, row.w - pause_width - time_width - hud_gap * 2.0f),
        8.0f};

    const double duration = game.play_duration;

    const double shown =
        std::clamp(state.timeline_dragging ? 0.0 : game.play_position, 0.0,
                   duration > 0.0 ? duration : 0.0);

    const float fraction =
        duration > 0.0 ? static_cast<float>(shown / duration) : 0.0f;

    const widget_id timeline_id = widget_key("play-timeline");

    frame.draw->fill_rounded(bar, engine::ui::theme::control,
                             engine::ui::corners{4.0f});

    if (fraction > 0.0f) {
        frame.draw->fill_rounded(
            {bar.x, bar.y, std::max(2.0f, bar.w * fraction), bar.h},

            engine::ui::theme::accent, engine::ui::corners{4.0f});
    }

    const bool hot = frame.hot(bar);

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = timeline_id;
        state.timeline_dragging = true;
        state.timeline_was_paused = game.play_paused;

        if (!game.play_paused) {
            core::request_replay_pause_toggle(game);
        }
    }

    if (state.timeline_dragging) {
        const float pointer_fraction = std::clamp(
            (frame.mouse.x - bar.x) / std::max(1.0f, bar.w), 0.0f, 1.0f);

        frame.draw->fill_rounded(
            {bar.x, bar.y, std::max(2.0f, bar.w * pointer_fraction), bar.h},

            engine::ui::theme::accent_hover, engine::ui::corners{4.0f});

        core::request_replay_seek(game, static_cast<double>(pointer_fraction) *
                                            duration);

        if (!frame.mouse_down) {
            state.timeline_dragging = false;

            if (!state.timeline_was_paused && game.play_paused) {
                core::request_replay_pause_toggle(game);
            }
        }
    }

    char time_text[64] = {};

    SDL_snprintf(time_text, sizeof(time_text),
                 engine::i18n::tr(engine::i18n::key::playTimeline).data(),
                 static_cast<int>(game.play_position),
                 static_cast<int>(duration));

    text_style time_style;
    time_style.size = hud_size;
    time_style.tint = engine::ui::theme::secondary;
    time_style.align = text_align::Right;
    time_style.line_height = row.h;

    const rect time_box{row.right() - time_width, row.y, time_width, row.h};

    draw_text_shadow(frame, time_text, time_box, time_style, time_shadow_alpha);

    frame.text->draw(*frame.draw, time_text, time_box, time_style);
}

void draw_dialog(core::state &game, frame_state &frame, play_state &state) {
    play::room &room = *core::active_play_room(game);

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
    style.scroll_gutter = dialog_scroll_gutter;
    style.fill = play_dialog_fill;
    style.border = engine::ui::theme::border;

    const engine::ui::color speaker_tint{
        room.dialog_color[0], room.dialog_color[1], room.dialog_color[2], 255};

    style.speaker_tint = speaker_tint;
    style.opacity = 1.0f;

    const rect content = dialogue_panel(frame, box, style);
    const bool observer = core::active_play_driver(game)->observer_mode();

    const float text_area_bottom =
        observer ? content.bottom()
                 : content.bottom() -
                       (chat_height + chat_padding + engine::ui::theme::stroke);

    float text_bottom = text_area_bottom - chat_margin;

    if (!observer) {
        const float divider_y = text_area_bottom;

        frame.draw->fill(
            {content.x, divider_y, content.w, engine::ui::theme::stroke},

            play_chat_divider);
    }

    if (room.dialog_voice) {
        const rect hint_box{content.x, text_bottom - voice_hint_height,
                            content.w, voice_hint_height};

        text_style hint_style;
        hint_style.size = 15;
        hint_style.tint = engine::ui::theme::secondary;
        hint_style.line_height = voice_hint_height;

        frame.text->draw(*frame.draw,
                         engine::i18n::tr(engine::i18n::key::playAiVoiceNotice),
                         hint_box, hint_style);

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

    const float expression_width =
        std::clamp(frame.text->measure(expression_label, measure_style(18)) +
                       engine::ui::theme::stroke * 2.0f + 24.0f,
                   expression_minimum, expression_maximum);

    const std::string &speak = send_label(game, state);

    const float send_width =
        std::max(send_minimum, frame.text->measure(speak, measure_style(18)) +
                                   engine::ui::theme::stroke * 2.0f + 24.0f);

    const float input_width =
        std::max(chat_minimum_width,
                 content.w - chat_gap * 2.0f - expression_width - send_width);

    const rect input_box{content.x, row_top, input_width, chat_height};

    const rect expression_box{input_box.right() + chat_gap, row_top,
                              expression_width, chat_height};

    const rect send_box{expression_box.right() + chat_gap, row_top, send_width,
                        chat_height};

    engine::ui::text_input(frame, widget_key("play-chat"), input_box,
                           state.chat, 0);

    button_style expression_style;
    expression_style.font_size = 18;

    if (engine::ui::button(
            frame, widget_key("play-expression"), expression_box,
            elided(frame, expression_label, 18,
                   expression_width - engine::ui::theme::stroke * 2.0f - 24.0f,
                   state.elided_label),
            expression_style)) {
        play::close_menus(state);
        state.expression_menu_open = true;
    }

    button_style speak_style;
    speak_style.primary = true;

    speak_style.disabled =
        state.chat.empty() ||
        play::utf8_count(state.chat.c_str()) > play_chat_max_characters ||
        !core::active_play_driver(game)->can_speak();

    if (engine::ui::button(
            frame, widget_key("play-send"), send_box,
            elided(frame, speak, 18,
                   send_width - engine::ui::theme::stroke * 2.0f - 24.0f,
                   state.elided_label),
            speak_style)) {
        send_play_chat(game, state);
    }
}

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
    style.size = 15;

    const float height = frame.text->line_height(style);

    const rect dialog_box = play_dialogue_box(frame);

    const rect box{dialog_box.x, dialog_box.y - play_dialogue_top_gap - height,
                   dialog_box.w, height};

    label(
        frame, box, state.voice_status_text, 15,
        engine::ui::theme::secondary.scaled_alpha(state.voice_status.current));
}

void draw_moderation_notice(core::state &game, frame_state &frame,
                            play_state &state) {
    const play::room &room = *core::active_play_room(game);

    const bool active = !room.moderation_notice.empty() &&
                        static_cast<std::uint64_t>(SDL_GetTicks()) -
                                room.moderation_notice_ticks <
                            moderation_notice_hold_ms;

    if (active) {
        state.moderation_notice_text = room.moderation_notice;
    }

    state.moderation_notice.target = active ? 1.0f : 0.0f;
    advance_fade(frame, state.moderation_notice);

    if (state.moderation_notice.current <= 0.0f ||
        state.moderation_notice_text.empty()) {
        return;
    }

    const rect box{0.0f, static_cast<float>(frame.dp_height) * 0.38f,
                   static_cast<float>(frame.dp_width), 72.0f};

    text_style style;
    style.size = 56;
    style.face = engine::ui::font_face::Title;
    style.align = text_align::Center;
    style.line_height = 72;
    style.wrap = true;

    style.tint =
        engine::ui::theme::error.scaled_alpha(state.moderation_notice.current);

    frame.text->draw(*frame.draw, state.moderation_notice_text, box, style);
}

/** The character name a stand option shows, copied because the cached row
    must stay valid after the session data behind it changes mid-fade. */
std::string character_label(const play::player &player) {
    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return std::string(
        net::wire_text(player.info.character_name, net::name_capacity));
}

void build_move_rows(const play::room &room,
                     std::vector<menu_option_row> &rows) {
    const int scene = play::current_scene(room);

    if (scene >= 0 &&
        static_cast<std::size_t>(scene) < room.map.scenes.size()) {
        const play::scene &entry =
            room.map.scenes[static_cast<std::size_t>(scene)];

        for (const int target : entry.adjacent) {
            if (target < 0 ||
                static_cast<std::size_t>(target) >= room.map.scenes.size()) {
                continue;
            }

            rows.push_back(

                {std::string(
                     room.map.scenes[static_cast<std::size_t>(target)].name),
                 widget_key("play-move-option",
                            static_cast<std::size_t>(target)),
                 true, 1, static_cast<std::uint32_t>(target)});
        }
    }

    if (rows.empty()) {
        rows.push_back(

            {std::string(engine::i18n::tr(engine::i18n::key::sceneNoAdjacent)),
             widget_key("play-option-none"), false});
    }
}

void build_stand_rows(const play::room &room,
                      std::vector<menu_option_row> &rows) {
    const play::player *self = room.self();

    if (self == nullptr) {
        rows.push_back(

            {std::string(engine::i18n::tr(engine::i18n::key::playNoCharacters)),
             widget_key("play-option-none"), false});

        return;
    }

    std::uint32_t self_key = 0;

    const bool alone =
        !room.group_key(*self, &self_key) || room.group_size(self_key) <= 1;

    rows.push_back(

        {std::string(engine::i18n::tr(engine::i18n::key::playStandAlone)),
         widget_key("play-stand-option", 0), !alone, 2, 0});

    for (const play::player &player : room.players) {
        if (player.info.in_game == 0 || player.info.id == self->info.id ||
            player.info.scene != self->info.scene) {
            continue;
        }

        std::uint32_t key = 0;

        if (!room.group_key(player, &key) || room.group_size(key) >= 3) {
            continue;
        }

        rows.push_back({character_label(player),
                        widget_key("play-stand-option", player.info.id),
                        !room.same_group(*self, player), 2, player.info.id});
    }
}

void build_expression_rows(const play::room &room,
                           std::vector<menu_option_row> &rows) {
    const play::player *self = room.self();

    if (self == nullptr || self->character.expressions.empty()) {
        rows.push_back(

            {std::string(engine::i18n::tr(engine::i18n::key::expressionNone)),
             widget_key("play-option-none"), false});

        return;
    }

    const std::uint32_t active = play::current_expression(*self);

    for (std::size_t index = 0; index < self->character.expressions.size();
         ++index) {
        rows.push_back({self->character.expressions[index].name,
                        widget_key("play-expression-option", index),
                        static_cast<std::uint32_t>(index) != active, 3,
                        static_cast<std::uint32_t>(index)});
    }
}

/** The teleport menu lists every presence an observer can watch: played
    characters and the unplayed unique roles, each followed by its player. */
void build_teleport_rows(const play::room &room,
                         std::vector<menu_option_row> &rows) {
    for (const play::player &player : room.players) {
        if (player.info.in_game == 0 || player.info.observer != 0) {
            continue;
        }

        const std::string character = character_label(player);

        const std::string_view player_label =
            player.info.virtual_role != 0
                ? engine::i18n::tr(engine::i18n::key::roleUnclaimed)
                : net::wire_text(player.info.nickname, net::name_capacity);

        char label[net::name_capacity * 2] = {};

        SDL_snprintf(
            label, sizeof(label),
            engine::i18n::tr(engine::i18n::key::playTeleportTarget).data(),
            character.c_str(), std::string(player_label).c_str());

        rows.push_back({label,
                        widget_key("play-teleport-option", player.info.id),
                        true, 4, player.info.id});
    }

    if (rows.empty()) {
        rows.push_back(

            {std::string(engine::i18n::tr(engine::i18n::key::playNoCharacters)),
             widget_key("play-option-none"), false});
    }
}

void activate_option(core::state &game, play_state &state,
                     const menu_option_row &row) {
    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !row.enabled) {
        return;
    }

    switch (row.kind) {
    case 1:
        driver->submit_move(static_cast<int>(row.value));
        break;
    case 2:
        driver->submit_stand(row.value);
        break;
    case 3:
        driver->submit_expression(row.value);
        break;
    case 4:
        driver->submit_teleport(row.value);
        break;
    default:
        play::close_menus(state);
        return;
    }

    play::close_menus(state);
}

void draw_options(core::state &game, frame_state &frame, play_state &state) {
    const int open_kind =
        state.expression_menu_open
            ? 3
            : (state.stand_menu_open ? 2
                                     : (state.teleport_menu_open
                                            ? 4
                                            : (state.move_menu_open ? 1 : 0)));

    if (open_kind != 0) {
        state.menus_kind = open_kind;
    }

    if (open_kind != 0 && state.menus.target == 0.0f) {
        state.menu_rows.clear();

        const play::room &room = *core::active_play_room(game);

        if (open_kind == 1) {
            build_move_rows(room, state.menu_rows);
        } else if (open_kind == 2) {
            build_stand_rows(room, state.menu_rows);
        } else if (open_kind == 3) {
            build_expression_rows(room, state.menu_rows);
        } else {
            build_teleport_rows(room, state.menu_rows);
        }

        state.menu_rows.push_back(

            {std::string(engine::i18n::tr(engine::i18n::key::menuClose)),
             widget_key("play-option-close"), true});
    }

    state.menus.target = open_kind != 0 ? 1.0f : 0.0f;
    advance_fade(frame, state.menus);

    const float opacity = std::clamp(state.menus.current, 0.0f, 1.0f);

    if (opacity <= 0.0f) {
        state.menus_kind = 0;
        state.menu_rows.clear();

        return;
    }

    const int kind = open_kind != 0 ? open_kind : state.menus_kind;

    std::optional<input_block> guard;

    if (open_kind == 0 || opacity < 1.0f) {
        guard.emplace(frame);
    }

    frame.draw->fill(frame.viewport, play_overlay_dim.scaled_alpha(opacity));

    if (kind == 0) {
        return;
    }

    const std::vector<menu_option_row> &rows = state.menu_rows;

    const float screen_width = static_cast<float>(frame.dp_width);
    const float screen_height = static_cast<float>(frame.dp_height);

    float widest = 0.0f;

    for (const menu_option_row &row : rows) {
        widest =
            std::max(widest, frame.text->measure(row.label, measure_style(18)));
    }

    const float width = std::clamp(widest + option_padding,
                                   screen_width * options_minimum_share,
                                   screen_width * options_maximum_share);

    const float content_height = static_cast<float>(rows.size()) * option_pitch;

    const float height =
        std::min(content_height, screen_height * options_maximum_height_share);

    const rect container{(screen_width - width) * 0.5f,
                         (screen_height - height) * 0.5f, width, height};

    const widget_id scroll_id = widget_key("play-options-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, container, content_height);

    float y = container.y + option_margin - offset;

    for (const menu_option_row &row : rows) {
        const rect box{container.x, y, width, option_height};

        if (box.bottom() >= container.y && box.y <= container.bottom()) {
            button_style style;
            style.font_size = 18;
            style.disabled = !row.enabled;
            style.alpha = opacity;

            if (engine::ui::button(
                    frame, row.id, box,
                    elided(frame, row.label, 18,
                           width - engine::ui::theme::stroke * 2.0f - 24.0f,
                           state.elided_label),
                    style)) {
                activate_option(game, state, row);
            }
        }

        y += option_pitch;
    }

    engine::ui::scroll_area_end(frame, scroll_id, container, content_height,
                                offset, opacity);
}

} // namespace

void draw_play_menus(core::state &game, frame_state &frame, play_state &state) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    {
        std::optional<input_block> guard;

        if (play_layers_visible(state)) {
            guard.emplace(frame);
        }

        draw_dialog(game, frame, state);

        if (!play_chat_blocked(state)) {
            draw_hud(game, frame, state);
        }
    }

    draw_voice_status(game, frame, state);
    draw_voice_label(frame, state);
    draw_moderation_notice(game, frame, state);
    draw_options(game, frame, state);
}

} // namespace mano::game::ui
