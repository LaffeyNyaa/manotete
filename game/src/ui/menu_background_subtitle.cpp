#include "manotete/game/ui/menu_background_subtitle.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/ui/text_shadow.h"

namespace manotete::game::ui {
namespace {
namespace key = engine::i18n::key;

using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float subtitle_fade_in_seconds = 0.25F;
constexpr float subtitle_fade_out_seconds = 0.3F;

/// A text-only line has no audio end to follow, so it keeps the subtitle up for
/// a fixed reading time; a voiced line whose clip never arrives falls back to
/// the same time instead of staying up forever.
constexpr double subtitle_text_hold_ms = 6500.0;

constexpr float subtitle_width_share = 0.72F;
constexpr float subtitle_bottom_margin = 56.0F;
constexpr int subtitle_text_size = 24;

/// The shadow fades with the subtitle but stays dimmer than the text, so it
/// reads as depth instead of a second line.
constexpr float subtitle_shadow_alpha_share = 0.65F;

/// The speaker and the line a subtitle shows; bundled because both are
/// borrowed text and swapping them would print the name in the body's place.
struct subtitle_line {
    std::string_view name;
    std::string_view text;
};

/// Formats the localized speaker and line; a line with no speaker, such as a
/// broadcast, shows as bare text instead of an empty name before the
/// separator.
/// @param line Zero-based line index.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string format_subtitle(const subtitle_line &line) {
    if (line.name.empty()) {
        return std::string{line.text};
    }

    return engine::i18n::format(key::menuBackgroundSubtitle, line.name,
                                line.text);
}

/// The scene a freshly heard utterance came from: the standing group latched
/// the speaker's scene with the line, and the last history entry still names
/// the speaker when it left that group already.
/// @param room Room state providing players, roles and history.
/// @return The requested value, or nullopt when none is available.
std::optional<int> dialog_scene(const play::room &room) {
    if (room.shown.active && room.shown.scene.has_value()) {
        return room.shown.scene;
    }

    if (!room.history.empty()) {
        const play::player *speaker =
            room.player_by_id(room.history.back().speaker);

        if (speaker != nullptr && speaker->info.scene >= 0) {
            return speaker->info.scene;
        }
    }

    return room.current_scene();
}
} // namespace

void menu_background_subtitle_helpers::reset_menu_subtitle(
    menu_subtitle &subtitle, std::uint64_t playhead_ms) {
    subtitle.state = menu_subtitle::phase::Hidden;
    subtitle.alpha = 0.0F;
    subtitle.shown = false;
    subtitle.voiced = false;
    subtitle.voice_seen = false;
    subtitle.dialog_ms = 0;
    subtitle.scene = std::nullopt;
    subtitle.floor_ms = playhead_ms;
}

void menu_background_subtitle_helpers::advance_menu_subtitle(
    menu_subtitle &subtitle, recording::playback &playback, double delta) {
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

        subtitle.line = format_subtitle(
            {.name = room.dialog_speaker_name, .text = room.dialog_text});

        subtitle.alpha = 0.0F;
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
            {.target = 1.0F, .speed = 1.0F / subtitle_fade_in_seconds},
            static_cast<float>(delta));

        if (subtitle.alpha >= 1.0F) {
            subtitle.alpha = 1.0F;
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
            {.target = 0.0F, .speed = 1.0F / subtitle_fade_out_seconds},
            static_cast<float>(delta));

        if (subtitle.alpha <= 0.0F) {
            subtitle.alpha = 0.0F;
            subtitle.state = menu_subtitle::phase::Hidden;
        }

        break;
    }
}

std::optional<int> menu_subtitle_scene(const menu_subtitle &subtitle) {
    if (subtitle.state == menu_subtitle::phase::Hidden ||
        subtitle.state == menu_subtitle::phase::FadeOut) {
        return std::nullopt;
    }

    return subtitle.scene;
}

void menu_background_subtitle_helpers::draw_menu_subtitle(
    engine::ui::frame &frame, const menu_subtitle &subtitle) {
    if (subtitle.state == menu_subtitle::phase::Hidden ||
        subtitle.alpha <= 0.0F || subtitle.line.empty()) {
        return;
    }

    text_style style = engine::ui::make_text_style(
        subtitle_text_size,
        engine::ui::theme::body_text.scaled_alpha(subtitle.alpha),
        text_align::Center);

    style.wrap = true;

    // Footage fills the window, so the line is measured and anchored against
    // the frame itself.
    const auto frame_width = static_cast<float>(frame.metrics().dp_width());
    const auto frame_bottom = static_cast<float>(frame.metrics().dp_height());

    const float width = frame_width * subtitle_width_share;

    const float height =
        frame.surfaces().text().measure_height(subtitle.line, style, width);

    const rect box{
        .x = (frame_width * 0.5F) - (width * 0.5F),
        .y = frame_bottom - subtitle_bottom_margin - height,
        .w = width,
        .h = height,
    };

    text_shadow_helpers::draw_text_shadow(frame, subtitle.line, box, style,
                                          subtitle.alpha *
                                              subtitle_shadow_alpha_share);

    frame.surfaces().text().draw(frame.surfaces().draw(), subtitle.line, box,
                                 style);
}
} // namespace manotete::game::ui
