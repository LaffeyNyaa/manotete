#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/menu_background_subtitle.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct overlay_local {
    static void draw_hud(core::game &game, overlay_state &state);
    static void draw_busy(core::game &game, overlay_state &state);

    static void draw_error_text(frame &frame, const overlay_state &state,
                                const rect &content, text_style &style,
                                float &text_width, float &text_height,
                                float alpha);

    static void draw_error_button(core::game &game, frame &frame,
                                  const rect &content, bool interactive,
                                  float alpha);

    static void draw_error(core::game &game, overlay_state &state,
                           bool interactive);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float hud_margin = 16.0F;
constexpr float hud_top = 18.0F;
constexpr float hud_width = 240.0F;
constexpr float panel_width = 380.0F;
constexpr float modal_text_line = 24.0F;
constexpr float modal_buttons_gap = 16.0F;
constexpr float track_gap = 12.0F;
constexpr float track_height = 26.0F;
constexpr float import_flow_speed = 0.65F;
constexpr float import_flow_fraction = 0.3F;

void overlay_local::draw_hud(core::game &game, overlay_state &state) {
    frame &frame = game.ui()->frame();

    state.hud_fade.sync(game.settings().show_fps);
    screen_helpers::advance_fade(frame, state.hud_fade);

    if (!state.hud_fade.visible()) {
        return;
    }

    const int fps = static_cast<int>(std::lround(game.fps()));

    const std::string text =
        engine::i18n::format(engine::i18n::key::hudFps, fps);

    const rect box{
        .x = static_cast<float>(frame.metrics().dp_width()) - hud_margin -
             hud_width,
        .y = hud_top,
        .w = hud_width,
        .h = static_cast<float>(engine::ui::theme::body_size) * 1.3F,
    };

    screen_helpers::label(
        frame, box, text, engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(state.hud_fade.current),
        text_align::Right);
}

/// The panel height a dialog body of `body_height` asks for, so the busy and
/// error dialogs share the title bar geometry every other dialog draws. The
/// panel clamps to the frame, so a tall message scrolls instead of
/// running off a short window.
/// @param body_height Scalar value in body height, in the units of the
/// surrounding layout.
/// @return Computed value in the units of the surrounding layout.
float modal_height(float body_height) {
    return dialog_content_top + body_height + dialog_padding +
           engine::ui::theme::stroke;
}

void overlay_local::draw_busy(core::game &game, overlay_state &state) {
    frame &frame = game.ui()->frame();

    const bool exporting = state.busy_exporting;

    const std::string_view title =
        engine::i18n::tr(exporting ? engine::i18n::key::exportingTitle
                                   : engine::i18n::key::importingTitle);

    const std::string_view hint =
        engine::i18n::tr(exporting ? engine::i18n::key::exportingHint
                                   : engine::i18n::key::importingHint);

    const float body = modal_text_line + track_gap + track_height;

    const dialog_window shell(frame,
                              {
                                  .width = panel_width,
                                  .height = modal_height(body),
                                  .margin = modal_margin,
                              },
                              title, state.busy.current, true);

    const float alpha = shell.alpha();
    const rect content = shell.content();

    const rect text_box{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = modal_text_line,
    };

    screen_helpers::label(frame, text_box, hint, engine::ui::theme::body_size,
                          engine::ui::theme::body_text.scaled_alpha(alpha));

    const rect track{
        .x = content.x,
        .y = content.y + modal_text_line + track_gap,
        .w = content.w,
        .h = track_height,
    };

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::input_radius);

    frame.surfaces().draw().fill_rounded(
        track, engine::ui::theme::input.scaled_alpha(alpha), radius);

    frame.surfaces().draw().stroke(
        track, engine::ui::theme::border.scaled_alpha(alpha), radius,
        engine::ui::theme::stroke);

    game.import_phase() = std::fmod(
        game.import_phase() + (frame.metrics().dt() * import_flow_speed), 1.0F);

    const float sweep = 1.0F - std::fabs(1.0F - (2.0F * game.import_phase()));
    const float bar_width = track.w * import_flow_fraction;

    const rect bar{
        .x = track.x + (sweep * (track.w - bar_width)),
        .y = track.y,
        .w = bar_width,
        .h = track.h,
    };

    frame.surfaces().draw().push_clip(track);

    frame.surfaces().draw().fill_rounded(
        bar, engine::ui::theme::blue.scaled_alpha(alpha), radius);

    frame.surfaces().draw().pop_clip();
}

void overlay_local::draw_error_text(frame &frame, const overlay_state &state,
                                    const rect &content, text_style &style,
                                    float &text_width, float &text_height,
                                    float alpha) {
    if (content.w != text_width) {
        text_width = std::max(1.0F, content.w);

        text_height = frame.surfaces().text().measure_height(
            state.error_message, style, text_width);
    }

    // The footer stays pinned to the panel's bottom edge and the message
    // scrolls above it, so a message longer than the viewport never pushes the
    // OK button off screen.
    const rect text_area{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = std::max(0.0F, content.bottom() -
                                engine::ui::theme::modal_footer_height -
                                modal_buttons_gap - content.y),
    };

    if (engine::ui::widget_detail::scrolls(text_area, text_height)) {
        text_width = engine::ui::widget_detail::scroll_content_width(
            text_area, text_height);

        text_height = frame.surfaces().text().measure_height(
            state.error_message, style, text_width);
    }

    const engine::ui::widget_id scroll_id = widget_key("overlay-error-text");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, text_area, text_height);

    frame.surfaces().text().draw(frame.surfaces().draw(), state.error_message,
                                 {
                                     .x = text_area.x,
                                     .y = text_area.y - offset,
                                     .w = text_width,
                                     .h = text_height,
                                 },
                                 style);

    frame.scrolling().scroll_area_end(
        scroll_id, text_area, {.content_height = text_height, .offset = offset},
        alpha);
}

void overlay_local::draw_error_button(core::game &game, frame &frame,
                                      const rect &content, bool interactive,
                                      float alpha) {
    const rect button_box{
        .x = content.x,
        .y = content.bottom() - engine::ui::theme::modal_footer_height,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    engine::ui::button_style button;
    button.alpha = alpha;
    interactivity_scope scope(frame, true);

    const bool activated =
        frame.buttons().button(widget_key("import-ok"), button_box,
                               engine::i18n::tr(engine::i18n::key::commonOk),
                               button) ||
        (interactive && (enter_pressed(frame) || escape_pressed(frame)));

    if (activated) {
        game.dialogs().set_error_open(false);
    }
}

void overlay_local::draw_error(core::game &game, overlay_state &state,
                               bool interactive) {
    frame &frame = game.ui()->frame();
    const float inset = dialog_padding + engine::ui::theme::stroke;
    const float footer_height = engine::ui::theme::modal_footer_height;

    const float probe_width =
        std::max(1.0F, std::min(panel_width,
                                static_cast<float>(frame.metrics().dp_width()) -
                                    (modal_margin * 2.0F)) -
                           (inset * 2.0F));

    text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::error.scaled_alpha(
            engine::ui::modal_alpha(state.error.current)),
        text_align::Left, modal_text_line);

    style.wrap = true;
    float text_width = probe_width;

    float text_height = frame.surfaces().text().measure_height(
        state.error_message, style, text_width);

    const float body = text_height + modal_buttons_gap + footer_height;

    const dialog_window shell(frame,
                              {
                                  .width = panel_width,
                                  .height = modal_height(body),
                                  .margin = modal_margin,
                              },
                              state.error_title, state.error.current,
                              interactive);

    const float alpha = shell.alpha();
    const rect content = shell.content();

    draw_error_text(frame, state, content, style, text_width, text_height,
                    alpha);

    draw_error_button(game, frame, content, interactive, alpha);
}
} // namespace

bool overlay_blocking(const core::game &game) {
    // A dialog that is still fading out keeps the screen below non-interactive
    // too, or a click would pass through the translucent panel.
    if (game.overlays() != nullptr &&
        (game.overlays()->busy.visible() || game.overlays()->error.visible())) {
        return true;
    }

    return game.import_job() != nullptr || game.packages().busy() ||
           game.packages().export_busy() || game.dialogs().error_open() ||
           (game.script_view() != nullptr &&
            game.script_view()->video_export.job != nullptr);
}

void ui::screen_host::draw_overlays() const {
    core::game &game = owner();

    if (game.overlays() == nullptr) {
        game.overlays_slot() = std::make_unique<overlay_state>();
    }

    overlay_state &state = *game.overlays();

    frame &frame = game.ui()->frame();

    frame.deferred().queue_readout(
        [&game, &state] { overlay_local::draw_hud(game, state); });

    if (game.backdrop().current() != nullptr &&
        game.screens().current_screen() != core::screen::Replay) {
        frame.deferred().queue_readout([&game] {
            menu_background_subtitle_helpers::draw_menu_subtitle(
                game.ui()->frame(), game.backdrop().current()->subtitle());
        });
    }

    const bool busy = game.import_job() != nullptr || game.packages().busy() ||
                      game.packages().export_busy();

    const bool error = !busy && game.dialogs().error_open();

    state_helpers::latch_busy_kind(state, busy, game.packages().export_busy());

    state.busy.sync(busy);
    state.error.sync(error);
    screen_helpers::advance_fade(frame, state.busy);
    screen_helpers::advance_fade(frame, state.error);

    if (error_dialog_idle(game.dialogs().error_open(), state.error)) {
        state.error_title.clear();
        state.error_message.clear();

        if (!state.error_queue.empty()) {
            state.error_title = std::move(state.error_queue.front().title);

            state.error_message = std::move(state.error_queue.front().message);

            state.error_queue.erase(state.error_queue.begin());
            game.dialogs().set_error_open(true);
        }
    }

    if (state.busy.visible()) {
        frame.deferred().queue_popup(
            [&game, &state] { overlay_local::draw_busy(game, state); });
    } else if (state.error.visible()) {
        frame.deferred().queue_popup([&game, &state, interactive = error] {
            overlay_local::draw_error(game, state, interactive);
        });
    }

    if (game.script_view() != nullptr &&
        game.script_view()->video_export.job != nullptr) {
        frame.deferred().queue_popup(
            [&game] { game.script_work_ui().draw_progress(); });
    }
}
} // namespace manotete::game::ui
