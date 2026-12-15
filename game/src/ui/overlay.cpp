#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/menu_background_subtitle.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;

/** Restores the frame's interactivity when the scope exits, so a call that
    throws while an overlay temporarily overrides the flag cannot leave every
    later frame non-interactive. */
struct interactivity_scope {
    engine::ui::frame_state &frame;
    bool restore;

    interactivity_scope(engine::ui::frame_state &target, bool value)
        : frame(target), restore(target.interactive) {
        frame.interactive = value;
    }

    ~interactivity_scope() { frame.interactive = restore; }

    interactivity_scope(const interactivity_scope &) = delete;
    interactivity_scope &operator=(const interactivity_scope &) = delete;
    interactivity_scope(interactivity_scope &&) = delete;
    interactivity_scope &operator=(interactivity_scope &&) = delete;
};

constexpr float hud_margin = 16.0F;
constexpr float hud_top = 18.0F;
constexpr float hud_width = 240.0F;
constexpr int hud_size = 18;

constexpr float panel_width = 380.0F;
constexpr float modal_text_line = 24.0F;
constexpr float modal_buttons_gap = 16.0F;
constexpr float track_gap = 12.0F;
constexpr float track_height = 26.0F;
constexpr float import_flow_speed = 0.65F;
constexpr float import_flow_fraction = 0.3F;

void draw_hud(core::state &game, overlay_state &state) {
    frame_state &frame = game.ui->frame();

    state.hud_fade.target = game.settings.show_fps ? 1.0F : 0.0F;
    advance_fade(frame, state.hud_fade);

    if (state.hud_fade.current <= 0.0F) {
        return;
    }

    const int fps = static_cast<int>(std::lround(game.fps));

    const std::string text =
        engine::i18n::format(engine::i18n::key::hudFps, fps);

    const rect box{
        .x = static_cast<float>(frame.dp_width) - hud_margin - hud_width,
        .y = hud_top,
        .w = hud_width,
        .h = static_cast<float>(hud_size) * 1.3F,
    };

    label(frame, box, text, hud_size,
          engine::ui::theme::body_text.scaled_alpha(state.hud_fade.current),
          text_align::Right);
}

/** Centers a panel whose body needs `body_height`, so the busy and error
    dialogs share the title bar geometry every other dialog draws. The panel
    clamps to the safe viewport, so a tall message scrolls instead of running
    off a short window. */
rect modal_panel(const frame_state &frame, float body_height) {
    const float height = dialog_content_top + body_height + dialog_padding +
                         engine::ui::theme::stroke;

    return engine::ui::panel_box(
        frame,
        {.width = panel_width, .height = height, .margin = modal_margin});
}

void draw_busy(core::state &game, overlay_state &state) {
    frame_state &frame = game.ui->frame();
    const float alpha = state.busy.current;

    const bool exporting = state.busy_exporting;

    const std::string_view title =
        engine::i18n::tr(exporting ? engine::i18n::key::exportingTitle
                                   : engine::i18n::key::importingTitle);

    const std::string_view hint =
        engine::i18n::tr(exporting ? engine::i18n::key::exportingHint
                                   : engine::i18n::key::importingHint);

    const float body = modal_text_line + track_gap + track_height;

    const rect panel = modal_panel(frame, body);

    const engine::ui::modal_scope backdrop{frame, alpha, false};

    const rect content = dialog_panel(frame, panel, title, alpha);

    const rect text_box{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = modal_text_line,
    };

    label(frame, text_box, hint, engine::ui::theme::body_size,
          engine::ui::theme::body_text.scaled_alpha(alpha));

    const rect track{
        .x = content.x,
        .y = content.y + modal_text_line + track_gap,
        .w = content.w,
        .h = track_height,
    };

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::input_radius);

    frame.draw->fill_rounded(
        track, engine::ui::theme::input.scaled_alpha(alpha), radius);

    frame.draw->stroke(track, engine::ui::theme::border.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    game.import_phase =
        std::fmod(game.import_phase + (frame.dt * import_flow_speed), 1.0F);

    const float sweep = 1.0F - std::fabs(1.0F - (2.0F * game.import_phase));
    const float bar_width = track.w * import_flow_fraction;

    const rect bar{
        .x = track.x + (sweep * (track.w - bar_width)),
        .y = track.y,
        .w = bar_width,
        .h = track.h,
    };

    frame.draw->push_clip(track);

    frame.draw->fill_gradient(
        bar, engine::ui::theme::accent_gradient_top.scaled_alpha(alpha),
        engine::ui::theme::accent_gradient_bottom.scaled_alpha(alpha), radius);

    frame.draw->pop_clip();
}

void draw_error(core::state &game, overlay_state &state, bool interactive) {
    frame_state &frame = game.ui->frame();
    const float alpha = state.error.current;
    const float inset = dialog_padding + engine::ui::theme::stroke;

    const float footer_height = engine::ui::theme::modal_footer_height;

    const float probe_width = std::max(
        1.0F, std::min(panel_width, static_cast<float>(frame.dp_width) -
                                        (modal_margin * 2.0F)) -
                  (inset * 2.0F));

    text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::error.scaled_alpha(alpha), text_align::Left,
        modal_text_line);

    style.wrap = true;

    float text_width = probe_width;

    float text_height =
        frame.text->measure_height(state.error_message, style, text_width);

    const float body = text_height + modal_buttons_gap + footer_height;

    const rect panel = modal_panel(frame, body);

    const engine::ui::modal_scope guard{frame, alpha, !interactive};

    const rect content = dialog_panel(frame, panel, state.error_title, alpha);

    if (content.w != text_width) {
        text_width = std::max(1.0F, content.w);

        text_height =
            frame.text->measure_height(state.error_message, style, text_width);
    }

    // The footer stays pinned to the panel's bottom edge and the message
    // scrolls above it, so a message longer than the viewport never pushes the
    // OK button off screen.
    const rect text_area{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = std::max(0.0F, content.bottom() - footer_height -
                                modal_buttons_gap - content.y),
    };

    if (engine::ui::widget_detail::scrolls(text_area, text_height)) {
        text_width = engine::ui::widget_detail::scroll_content_width(
            text_area, text_height);

        text_height =
            frame.text->measure_height(state.error_message, style, text_width);
    }

    const engine::ui::widget_id scroll_id = widget_key("overlay-error-text");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, text_area, text_height);

    frame.text->draw(*frame.draw, state.error_message,
                     {
                         .x = text_area.x,
                         .y = text_area.y - offset,
                         .w = text_width,
                         .h = text_height,
                     },
                     style);

    engine::ui::scroll_area_end(
        frame, scroll_id, text_area,
        {.content_height = text_height, .offset = offset}, alpha);

    const rect button_box{
        .x = content.x,
        .y = content.bottom() - footer_height,
        .w = content.w,
        .h = footer_height,
    };

    engine::ui::button_style button;
    button.alpha = alpha;

    interactivity_scope scope(frame, true);

    const bool activated =
        engine::ui::button(frame, widget_key("import-ok"), button_box,
                           engine::i18n::tr(engine::i18n::key::commonOk),
                           button) ||
        (interactive && (enter_pressed(frame) || escape_pressed(frame)));

    if (activated) {
        game.error_open = false;
    }
}
} // namespace

bool overlay_blocking(const core::state &game) {
    // A dialog that is still fading out keeps the screen below non-interactive
    // too, or a click would pass through the translucent panel.
    if (game.overlays != nullptr && (game.overlays->busy.current > 0.0F ||
                                     game.overlays->error.current > 0.0F)) {
        return true;
    }

    return game.import_job != nullptr || game.package_busy ||
           game.package_export_busy || game.error_open ||
           (game.script_view != nullptr &&
            game.script_view->video_export.job != nullptr);
}

void draw_overlays(core::state &game) {
    if (game.overlays == nullptr) {
        game.overlays = std::make_unique<overlay_state>();
    }

    overlay_state &state = *game.overlays;

    frame_state &frame = game.ui->frame();

    frame.readouts.emplace_back([&game, &state] { draw_hud(game, state); });

    if (game.menu_background != nullptr &&
        game.current_screen != core::screen::Replay) {
        frame.readouts.emplace_back([&game] {
            draw_menu_subtitle(game.ui->frame(),
                               game.menu_background->subtitle());
        });
    }

    const bool busy = game.import_job != nullptr || game.package_busy ||
                      game.package_export_busy;

    const bool error = !busy && game.error_open;

    latch_busy_kind(state, busy, game.package_export_busy);

    state.busy.target = busy ? 1.0F : 0.0F;
    state.error.target = error ? 1.0F : 0.0F;
    advance_fade(frame, state.busy);
    advance_fade(frame, state.error);

    if (error_dialog_idle(game.error_open, state.error)) {
        state.error_title.clear();
        state.error_message.clear();

        if (!state.error_queue.empty()) {
            state.error_title = std::move(state.error_queue.front().title);

            state.error_message = std::move(state.error_queue.front().message);

            state.error_queue.erase(state.error_queue.begin());
            game.error_open = true;
        }
    }

    if (state.busy.current > 0.0F) {
        frame.popups.emplace_back([&game, &state] { draw_busy(game, state); });
    } else if (state.error.current > 0.0F) {
        frame.popups.emplace_back([&game, &state, interactive = error] {
            draw_error(game, state, interactive);
        });
    }

    if (game.script_view != nullptr &&
        game.script_view->video_export.job != nullptr) {
        frame.popups.emplace_back(
            [&game] { script_export::draw_progress(game); });
    }
}

void clear_departed_screen_dialogs(core::state &game) {
    game.return_menu_confirm_open = false;
    game.return_menu_confirm_alpha = 0.0F;

    game.delete_confirm_open = false;
    game.delete_type = core::delete_kind::None;
    game.delete_index = 0;

    if (game.package_modal_active == core::package_modal::Message ||
        game.package_modal_active == core::package_modal::Import) {
        core::close_package_modal(game);
    }

    if (game.package_modal_active == core::package_modal::None) {
        game.package_message.clear();
        game.package_overwrite_text.clear();
    }

    const auto reset_dialog = [](fade &value) {
        value.current = 0.0F;
        value.target = 0.0F;
    };

    if (game.editor_view != nullptr) {
        card_list_state &view = *game.editor_view;

        reset_dialog(view.delete_modal);
        reset_dialog(view.import_modal);
        reset_dialog(view.overwrite_modal);
        reset_dialog(view.message_modal);

        view.import_text.clear();
        view.overwrite_text.clear();
        view.message_text.clear();
    }

    if (game.character_view != nullptr) {
        character_state &view = *game.character_view;

        reset_dialog(view.expression_modal);
        reset_dialog(view.terms_modal);
        reset_dialog(view.delete_modal);
        reset_dialog(view.package_message_modal);

        view.package_message_text.clear();
    }

    if (game.map_view != nullptr) {
        map_state &view = *game.map_view;

        reset_dialog(view.context_menu);
        reset_dialog(view.delete_modal);
        reset_dialog(view.music_modal);
        reset_dialog(view.package_message_modal);

        view.package_message_text.clear();
    }

    if (game.scene_view != nullptr) {
        reset_dialog(game.scene_view->adjacent_modal);
    }

    if (game.join_view != nullptr) {
        join_state &view = *game.join_view;

        reset_dialog(view.add_modal);
        reset_dialog(view.delete_modal);

        view.add_error.clear();
        view.add_address.clear();
        view.add_focus = false;
        view.delete_text.clear();
        view.refreshed = false;
        view.leave_pending = false;
        view.click_timer = 0.0F;
        view.click_index = static_cast<std::size_t>(-1);
    }
}
} // namespace manotete::game::ui
