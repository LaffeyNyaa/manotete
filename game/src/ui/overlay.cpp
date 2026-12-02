#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "mano/engine/i18n/locale.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screens.h"
#include "mano/game/ui/script_export.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::color;
using engine::ui::corners;
using engine::ui::font_face;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float hud_margin = 16.0f;
constexpr float hud_top = 18.0f;
constexpr float hud_width = 240.0f;
constexpr int hud_size = 18;

constexpr float panel_width = 380.0f;
constexpr float panel_padding = 20.0f;
constexpr float modal_title_height = 34.0f;
constexpr float modal_title_gap = 9.0f;
constexpr float modal_text_gap = 10.0f;
constexpr float modal_text_line = 24.0f;
constexpr float modal_buttons_gap = 16.0f;
constexpr float modal_button_height = 40.0f;
constexpr float track_gap = 12.0f;
constexpr float track_height = 26.0f;
constexpr float import_flow_speed = 0.65f;
constexpr float import_flow_fraction = 0.3f;

void draw_hud(core::state &game, overlay_state &state) {
    frame_state &frame = game.ui->frame();

    state.hud_fade.target = game.settings.show_fps ? 1.0f : 0.0f;
    advance_fade(frame, state.hud_fade);

    if (state.hud_fade.current <= 0.0f) {
        return;
    }

    char text[64] = {};
    const int fps = static_cast<int>(game.fps + 0.5f);

    SDL_snprintf(text, sizeof(text),
                 engine::i18n::tr(engine::i18n::key::hudFps).data(), fps);

    const rect box{static_cast<float>(frame.dp_width) - hud_margin - hud_width,
                   hud_top, hud_width, static_cast<float>(hud_size) * 1.3f};

    label(frame, box, text, hud_size,
          engine::ui::theme::body_text.scaled_alpha(state.hud_fade.current),
          text_align::Right);
}

void draw_panel_shell(frame_state &frame, const rect &panel, float alpha) {
    const corners radius{engine::ui::theme::panel_radius};
    const color top = engine::ui::theme::dialog_top.scaled_alpha(alpha);
    const color bottom = engine::ui::theme::dialog_bottom.scaled_alpha(alpha);
    const color border = engine::ui::theme::border_strong.scaled_alpha(alpha);

    frame.draw->fill_gradient(panel, top, bottom, radius);
    frame.draw->stroke(panel, border, radius, engine::ui::theme::stroke);
}

float draw_modal_title(frame_state &frame, const rect &panel, float top,
                       std::string_view title, float alpha) {
    const rect box{panel.x + panel_padding, top, panel.w - panel_padding * 2.0f,
                   modal_title_height};

    text_style style = engine::ui::make_text_style(
        engine::ui::theme::section_size,
        engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        modal_text_line, font_face::Title);

    frame.text->draw(*frame.draw, title, box, style);

    const float line_y = box.bottom() + modal_title_gap;
    frame.draw->fill({box.x, line_y, box.w, engine::ui::theme::stroke},
                     engine::ui::theme::accent_line.scaled_alpha(alpha));

    return line_y + engine::ui::theme::stroke + modal_text_gap;
}

float content_height(float text_extra) {
    return panel_padding * 2.0f + modal_title_height + modal_title_gap +
           engine::ui::theme::stroke + modal_text_gap + text_extra;
}

rect centered_panel(const frame_state &frame, float height) {
    const float width = static_cast<float>(frame.dp_width);
    const float screen_height = static_cast<float>(frame.dp_height);

    return {(width - panel_width) * 0.5f, (screen_height - height) * 0.5f,
            panel_width, height};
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

    const rect panel = centered_panel(
        frame, content_height(modal_text_line + track_gap + track_height));

    frame.draw->fill(frame.viewport,
                     engine::ui::theme::dim.scaled_alpha(alpha));

    draw_panel_shell(frame, panel, alpha);

    float top =
        draw_modal_title(frame, panel, panel.y + panel_padding, title, alpha);

    const rect text_box{panel.x + panel_padding, top,
                        panel.w - panel_padding * 2.0f, modal_text_line};

    label(frame, text_box, hint, engine::ui::theme::body_size,
          engine::ui::theme::body_text.scaled_alpha(alpha));

    top = text_box.bottom() + track_gap;

    const rect track{panel.x + panel_padding, top,
                     panel.w - panel_padding * 2.0f, track_height};

    const corners radius{engine::ui::theme::input_radius};

    frame.draw->fill_rounded(
        track, engine::ui::theme::input.scaled_alpha(alpha), radius);

    frame.draw->stroke(track, engine::ui::theme::border.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    game.import_phase =
        std::fmod(game.import_phase + frame.dt * import_flow_speed, 1.0f);

    const float sweep = 1.0f - std::fabs(1.0f - 2.0f * game.import_phase);
    const float bar_width = track.w * import_flow_fraction;

    const rect bar{track.x + sweep * (track.w - bar_width), track.y, bar_width,
                   track.h};

    frame.draw->push_clip(track);

    frame.draw->fill_gradient(
        bar, engine::ui::theme::accent_gradient_top.scaled_alpha(alpha),
        engine::ui::theme::accent_gradient_bottom.scaled_alpha(alpha), radius);

    frame.draw->pop_clip();
}

void draw_error(core::state &game, overlay_state &state, bool interactive) {
    frame_state &frame = game.ui->frame();
    const float alpha = state.error.current;
    const float content_width = panel_width - panel_padding * 2.0f;

    std::optional<input_block> guard;

    if (!interactive) {
        guard.emplace(frame);
    }

    text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::error.scaled_alpha(alpha), text_align::Left,
        modal_text_line);

    style.wrap = true;

    const float text_height =
        frame.text->measure_height(state.error_message, style, content_width);

    const rect panel =
        centered_panel(frame, content_height(text_height + modal_buttons_gap +
                                             modal_button_height));

    frame.draw->fill(frame.viewport,
                     engine::ui::theme::dim.scaled_alpha(alpha));

    draw_panel_shell(frame, panel, alpha);

    float top = draw_modal_title(frame, panel, panel.y + panel_padding,
                                 state.error_title, alpha);

    const rect text_box{panel.x + panel_padding, top, content_width,
                        text_height};

    frame.text->draw(*frame.draw, state.error_message, text_box, style);

    top = text_box.bottom() + modal_buttons_gap;

    const rect button_box{panel.x + panel_padding, top, content_width,
                          modal_button_height};

    engine::ui::button_style button;
    button.alpha = alpha;

    const bool was_interactive = frame.interactive;

    frame.interactive = true;

    const bool activated =
        engine::ui::button(frame, widget_key("import-ok"), button_box,
                           engine::i18n::tr(engine::i18n::key::commonOk),
                           button) ||
        (interactive && (enter_pressed(frame) || escape_pressed(frame)));

    frame.interactive = was_interactive;

    if (activated) {
        game.error_open = false;
    }
}

} // namespace

bool overlay_blocking(const core::state &game) {
    // A dialog that is still fading out keeps the screen below non-interactive
    // too, or a click would pass through the translucent panel.
    if (game.overlays != nullptr && (game.overlays->busy.current > 0.0f ||
                                     game.overlays->error.current > 0.0f)) {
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

    frame.readouts.push_back([&game, &state]() { draw_hud(game, state); });

    const bool busy = game.import_job != nullptr || game.package_busy ||
                      game.package_export_busy;

    const bool error = !busy && game.error_open;

    latch_busy_kind(busy, game.package_export_busy, state.busy_open,
                    state.busy_exporting);

    state.busy.target = busy ? 1.0f : 0.0f;
    state.error.target = error ? 1.0f : 0.0f;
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

    if (state.busy.current > 0.0f) {
        frame.popups.push_back([&game, &state]() { draw_busy(game, state); });
    } else if (state.error.current > 0.0f) {
        frame.popups.push_back([&game, &state, interactive = error]() {
            draw_error(game, state, interactive);
        });
    }

    if (game.script_view != nullptr &&
        game.script_view->video_export.job != nullptr) {
        frame.popups.push_back(
            [&game]() { script_export::draw_progress(game); });
    }
}

void clear_departed_screen_dialogs(core::state &game) {
    game.return_menu_confirm_open = false;
    game.return_menu_confirm_alpha = 0.0f;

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
        value.current = 0.0f;
        value.target = 0.0f;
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
}

} // namespace mano::game::ui
