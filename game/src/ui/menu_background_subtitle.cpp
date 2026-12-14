#include "manotete/game/ui/menu_background_subtitle.h"

#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/playback.h"

namespace manotete::game::ui {
namespace {
namespace key = engine::i18n::key;

using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float subtitle_fade_in_seconds = 0.25f;
constexpr float subtitle_fade_out_seconds = 0.3f;

/** A text-only line has no audio end to follow, so it keeps the subtitle up for
    a fixed reading time; a voiced line whose clip never arrives falls back to
    the same time instead of staying up forever. */
constexpr double subtitle_text_hold_ms = 6500.0;

constexpr float subtitle_width_share = 0.72f;
constexpr float subtitle_bottom_margin = 56.0f;
constexpr int subtitle_text_size = 24;

/** The shadow fades with the subtitle but stays dimmer than the text, so it
    reads as depth instead of a second line. */
constexpr float subtitle_shadow_alpha_share = 0.65f;

constexpr float text_shadow_offset = 1.0f;

/** Formats the localized speaker and line; a line with no speaker, such as a
    broadcast, shows as bare text instead of an empty name before the
    separator. */
std::string format_subtitle(const std::string &name, const std::string &text) {
    if (name.empty()) {
        return text;
    }

    return engine::i18n::format(key::menuBackgroundSubtitle, name.c_str(),
                                text.c_str());
}

/** Paints the black offset copy that shadows the line drawn after it, so the
    subtitle stays readable over bright footage. The copy reuses the caller's
    box and style, so wrapping and measurement match the line exactly, and the
    caller passes the line's own opacity in so both fade together. */
void draw_text_shadow(engine::ui::frame_state &frame, std::string_view text,
                      const rect &box, const text_style &style, float alpha) {
    text_style shadow = style;
    shadow.tint = engine::ui::theme::backdrop.scaled_alpha(alpha);

    const rect offset{
        .x = box.x + text_shadow_offset,
        .y = box.y + text_shadow_offset,
        .w = box.w,
        .h = box.h,
    };

    frame.text->draw(*frame.draw, text, offset, shadow);
}

/** The scene a freshly heard utterance came from: the standing group latched
    the speaker's scene with the line, and the last history entry still names
    the speaker when it left that group already. */
int dialog_scene(const play::room &room) {
    if (room.shown.active && room.shown.scene >= 0) {
        return static_cast<int>(room.shown.scene);
    }

    if (!room.history.empty()) {
        const play::player *speaker =
            room.player_by_id(room.history.back().speaker);

        if (speaker != nullptr) {
            return static_cast<int>(speaker->info.scene);
        }
    }

    return static_cast<int>(room.current_scene());
}
} // namespace

void reset_menu_subtitle(menu_subtitle &subtitle, std::uint64_t playhead_ms) {
    subtitle.state = menu_subtitle::phase::Hidden;
    subtitle.alpha = 0.0f;
    subtitle.shown = false;
    subtitle.voiced = false;
    subtitle.voice_seen = false;
    subtitle.dialog_ms = 0;
    subtitle.scene = -1;
    subtitle.floor_ms = playhead_ms;
}

void advance_menu_subtitle(menu_subtitle &subtitle,
                           recording::playback &playback, double delta) {
    const play::room &room = playback.room();
    const std::uint64_t dialog_ms = playback.dialog_time_ms();

    const bool heard =
        dialog_ms >= subtitle.floor_ms || playback.voice_active();

    const bool fresh = room.dialog_active && !room.dialog_text.empty() && heard;

    if (fresh && (!subtitle.shown || dialog_ms > subtitle.dialog_ms)) {
        subtitle.shown = true;
        subtitle.voiced = room.dialog_voice;
        subtitle.dialog_ms = dialog_ms;
        subtitle.voice_seen = false;
        subtitle.scene = dialog_scene(room);

        subtitle.line =
            format_subtitle(room.dialog_speaker_name, room.dialog_text);

        subtitle.alpha = 0.0f;
        subtitle.state = menu_subtitle::phase::FadeIn;
    }

    const bool voice = playback.voice_active();

    if (voice) {
        subtitle.voice_seen = true;
    }

    switch (subtitle.state) {
    case menu_subtitle::phase::Hidden:
        break;

    case menu_subtitle::phase::FadeIn:
        subtitle.alpha = engine::core::approach(
            subtitle.alpha,
            {.target = 1.0f, .speed = 1.0f / subtitle_fade_in_seconds},
            static_cast<float>(delta));

        if (subtitle.alpha >= 1.0f) {
            subtitle.alpha = 1.0f;
            subtitle.state = menu_subtitle::phase::Hold;
        }

        break;

    case menu_subtitle::phase::Hold: {
        const double elapsed_ms = (playback.position() * 1000.0) -
                                  static_cast<double>(subtitle.dialog_ms);

        const bool reading = (subtitle.voiced ? !subtitle.voice_seen : true) &&
                             elapsed_ms < subtitle_text_hold_ms;

        if (!voice && !reading) {
            subtitle.state = menu_subtitle::phase::FadeOut;
        }

        break;
    }

    case menu_subtitle::phase::FadeOut:
        subtitle.alpha = engine::core::approach(
            subtitle.alpha,
            {.target = 0.0f, .speed = 1.0f / subtitle_fade_out_seconds},
            static_cast<float>(delta));

        if (subtitle.alpha <= 0.0f) {
            subtitle.alpha = 0.0f;
            subtitle.state = menu_subtitle::phase::Hidden;
        }

        break;
    }
}

int menu_subtitle_scene(const menu_subtitle &subtitle) {
    if (subtitle.state == menu_subtitle::phase::Hidden ||
        subtitle.state == menu_subtitle::phase::FadeOut) {
        return -1;
    }

    return subtitle.scene;
}

void draw_menu_subtitle(engine::ui::frame_state &frame,
                        const menu_subtitle &subtitle) {
    if (subtitle.state == menu_subtitle::phase::Hidden ||
        subtitle.alpha <= 0.0f || subtitle.line.empty()) {
        return;
    }

    text_style style = engine::ui::make_text_style(
        subtitle_text_size,
        engine::ui::theme::body_text.scaled_alpha(subtitle.alpha),
        text_align::Center);

    style.wrap = true;

    // The line is measured and anchored inside the area the system never
    // covers: footage fills the window, but a subtitle a navigation bar eats is
    // the one thing over that footage the player has to read.
    const auto safe_width = static_cast<float>(frame.dp_width);
    const auto safe_bottom = static_cast<float>(frame.dp_height);

    const float width = safe_width * subtitle_width_share;

    const float height =
        frame.text->measure_height(subtitle.line, style, width);

    const rect box{
        .x = (safe_width * 0.5f) - (width * 0.5f),
        .y = safe_bottom - subtitle_bottom_margin - height,
        .w = width,
        .h = height,
    };

    draw_text_shadow(frame, subtitle.line, box, style,
                     subtitle.alpha * subtitle_shadow_alpha_share);

    frame.text->draw(*frame.draw, subtitle.line, box, style);
}
} // namespace manotete::game::ui
