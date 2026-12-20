#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_edit {
namespace {
using engine::ui::make_text_style;
using engine::ui::row_height;

constexpr float top_padding_right = 110.0F;
constexpr float saved_margin_right = 4.0F;
constexpr float button_gap = 8.0F;
constexpr float bar_height = 34.0F;
constexpr float nav_height = 38.0F;
constexpr float readout_indent = -3.0F;
constexpr float bar_row_indent = -3.0F;

/// The back button keeps a floor width so labels stay one row.
float back_button_width(const frame_state &frame) {
    return std::max(
        146.0F,
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonBack)));
}

/// The two readout rows repeat the same caption every frame until navigation
/// moves, so the string waits behind the numbers and language it shows.
struct bar_readouts {
    static bar_readouts &instance() {
        static bar_readouts readouts;
        return readouts;
    }

    const std::string &text(bool scene_row, std::size_t index,
                            std::size_t total) {
        label_cache &slot = scene_row ? scene : line;

        std::uint64_t key =
            label_key_text(label_key_seed(), engine::i18n::language());

        key = label_key_value(key, scene_row ? 1U : 0U);
        key = label_key_value(key, index);
        key = label_key_value(key, total);

        if (!slot.matches(key)) {
            const std::string_view label = engine::i18n::tr(
                scene_row ? engine::i18n::key::scriptSceneLabel
                          : engine::i18n::key::scriptDialogueLabel);

            const std::size_t shown = total == 0 ? 0 : index + 1;

            slot.store(key, std::to_string(shown) + "/" +
                                std::to_string(total) + " " +
                                std::string(label));
        }

        return slot.text();
    }

    label_cache scene;
    label_cache line;
};

void draw_back_and_title(core::state &game, frame_state &frame, float alpha,
                         float &right_edge) {
    const float back_width = back_button_width(frame);

    const rect back_box{
        .x = page_padding_x,
        .y = 12.0F,
        .w = back_width,
        .h = 40.0F,
    };

    if (chrome_button(frame, widget_key("script-back"), back_box,
                      engine::i18n::tr(engine::i18n::key::commonBack), alpha)) {
        script_flow::escape(game);
    }

    const float title_left = back_box.right() + 12.0F;

    const std::string_view title =
        engine::i18n::tr(engine::i18n::key::scriptEditorTitle);

    const text_style style = make_text_style(
        engine::ui::theme::title_size,
        engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        back_box.h, engine::ui::font_face::Title);

    const float title_width = frame.text->measure(title, style);

    frame.text->draw(*frame.draw, title,
                     {
                         .x = title_left + 13.0F,
                         .y = back_box.y,
                         .w = title_width,
                         .h = back_box.h,
                     },
                     style);

    right_edge = title_left + 13.0F + title_width;
}

/// The "3 / 12" caption between the navigation arrows.
const std::string &bar_readout_text(const script_state &state,
                                    const data::script_document *script,
                                    const data::script_scene_entry *scene,
                                    bool scene_row) {
    if (scene_row && script == nullptr) {
        static const std::string empty;
        return empty;
    }

    std::size_t index = 0;
    std::size_t total = 0;

    if (scene_row) {
        index = state.scene_index;
        total = script->scenes.size();
    } else {
        index = state.line_index;
        total = scene == nullptr ? 0 : scene->lines.size();
    }

    return bar_readouts::instance().text(scene_row, index, total);
}

/// Which edit operations the selected row currently allows.
std::array<bool, 6> enabled_ops(std::size_t index, bool scene_row,
                                std::size_t count,
                                const data::script_document *script,
                                const data::script_scene_entry *scene) {
    return {
        scene_row || (script != nullptr && scene != nullptr),
        count > 0,
        count > 0,
        count > 0,
        count > 0 && index > 0,
        count > 0 && index + 1 < count,
    };
}

void draw_bar_row(core::state &game, frame_state &frame, script_state &state,
                  float alpha, float y, bool scene_row) {
    data::script_document *script = current_script(game);
    const data::script_scene_entry *scene = selected_scene(game);

    const std::string &readout =
        bar_readout_text(state, script, scene, scene_row);

    const std::size_t scene_count =
        script == nullptr ? 0 : script->scenes.size();

    const std::size_t line_count = scene == nullptr ? 0 : scene->lines.size();
    const std::size_t index = scene_row ? state.scene_index : state.line_index;
    const std::size_t count = scene_row ? scene_count : line_count;

    const std::array<std::string_view, 6> op_labels{
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::scriptInsert),
        engine::i18n::tr(engine::i18n::key::scriptActionDuplicate),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::scriptMoveUp),
        engine::i18n::tr(engine::i18n::key::scriptMoveDown),
    };

    const std::array<edit_op, 6> ops{
        edit_op::Add,    edit_op::Insert, edit_op::Duplicate,
        edit_op::Delete, edit_op::Up,     edit_op::Down,
    };

    const std::array<bool, 6> enabled =
        enabled_ops(index, scene_row, count, script, scene);

    const float nav_width =
        button_width(frame, "<", {.size = 18, .padding = 10.0F});

    const text_style readout_style = make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        bar_height, engine::ui::font_face::Title);

    const float readout_width = frame.text->measure(readout, readout_style);

    std::array<float, 6> op_widths{};

    std::ranges::transform(
        op_labels, op_widths.begin(), [&frame](std::string_view label) {
            return button_width(frame, label, {.size = 15, .padding = 10.0F});
        });

    const float total = 6.0F + nav_width + 6.0F + readout_width + 12.0F + 6.0F +
                        nav_width +
                        std::accumulate(op_widths.begin(), op_widths.end(),
                                        0.0F, [](float sum, float width) {
                                            return sum + (width + 6.0F);
                                        });

    // A bar narrower than the row keeps its left edge at the page margin: the
    // row may still clip right, but its controls stay reachable instead of
    // vanishing past the left edge where nothing scrolls them back.
    float x = std::max(page_padding_x,
                       ((static_cast<float>(frame.dp_width) - total) * 0.5F) +
                           6.0F + bar_row_indent);

    if (chrome_button(frame,
                      widget_key("script-scene-prev", scene_row ? 0U : 1U),
                      {.x = x, .y = y, .w = nav_width, .h = nav_height}, "<",
                      alpha, {.enabled = index > 0})) {
        if (scene_row) {
            --state.scene_index;
            state.line_index = 0;
        } else if (state.line_index > 0) {
            --state.line_index;
        }

        state.text_scene = std::nullopt;
        state.text_line = std::nullopt;
        reset_column_scroll(game);
    }

    x += nav_width + 6.0F;

    frame.text->draw(*frame.draw, readout,
                     {
                         .x = x + readout_indent,
                         .y = y + 3.0F,
                         .w = readout_width,
                         .h = bar_height,
                     },
                     readout_style);

    x += readout_width + 12.0F;

    for (std::size_t item = 0; item < op_labels.size(); ++item) {
        const float width = op_widths.at(item);

        const widget_id id =
            widget_key("script-op", item + (scene_row ? 0U : 8U));

        if (chrome_button(frame, id,
                          {.x = x, .y = y, .w = width, .h = bar_height},
                          op_labels.at(item), alpha,
                          {.enabled = enabled.at(item), .size = 15})) {
            if (scene_row) {
                run_scene_op(game, ops.at(item));
            } else {
                run_line_op(game, ops.at(item));
            }
        }

        x += width + 6.0F;
    }

    if (chrome_button(
            frame, widget_key("script-scene-next", scene_row ? 0U : 1U),
            {.x = x + 6.0F, .y = y, .w = nav_width, .h = nav_height}, ">",
            alpha, {.enabled = count > 0 && index + 1 < count})) {
        if (scene_row) {
            ++state.scene_index;
            state.line_index = 0;
        } else {
            ++state.line_index;
        }

        state.text_scene = std::nullopt;
        state.text_line = std::nullopt;
        reset_column_scroll(game);
    }
}
} // namespace

void draw_top_bar(core::state &game, frame_state &frame, script_state &state,
                  float alpha) {
    const rect bar = editor_top_bar(frame);
    const float width = bar.w;

    frame.draw->fill(
        bar, engine::ui::theme::panel.with_alpha(0xE8).scaled_alpha(alpha));

    frame.draw->fill(
        {.x = bar.x, .y = bar.bottom() - 1.0F, .w = bar.w, .h = 1.0F},
        engine::ui::theme::border.scaled_alpha(alpha));

    float right_edge = 0.0F;
    draw_back_and_title(game, frame, alpha, right_edge);

    text_style saved_style =
        make_text_style(engine::ui::theme::small_size,
                        engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, row_height);

    const std::string_view saved =
        engine::i18n::tr(engine::i18n::key::scriptSaved);

    const float saved_width = frame.text->measure(saved, saved_style);

    const float saved_left =
        width - top_padding_right - saved_width - saved_margin_right;

    const bool preview = state.preview_active;

    const bool export_supported = video::export_job::supported();

    const bool export_ready = !preview &&
                              !ui::script_export::settings_open(game) &&
                              state.video_export.job == nullptr;

    const bool preview_scene_ready = !preview && preview_available(game, true);

    const bool preview_script_ready =
        !preview && preview_available(game, false);

    const std::string_view preview_scene_label =
        engine::i18n::tr(engine::i18n::key::scriptPreviewScene);

    const std::string_view preview_script_label =
        engine::i18n::tr(engine::i18n::key::scriptPreviewScript);

    const std::string_view export_label =
        engine::i18n::tr(engine::i18n::key::scriptExportVideo);

    float preview_width = button_width(frame, preview_scene_label);

    preview_width =
        std::max(preview_width, button_width(frame, preview_script_label));

    if (export_supported) {
        preview_width =
            std::max(preview_width, button_width(frame, export_label));
    }

    const float stop_width = button_width(
        frame, engine::i18n::tr(engine::i18n::key::scriptStopPreview));

    const float group_width =
        (preview ? stop_width + button_gap : 0.0F) +
        (export_supported ? (preview_width * 3.0F) + (button_gap * 2.0F)
                          : (preview_width * 2.0F) + button_gap);

    // The group hugs the title while the bar is wide, but a short bar would
    // otherwise push the last button clean off the right edge and make preview,
    // export and stop unreachable: slide the group left until it fits, stopping
    // at the back button it must never cover.
    const float buttons_left =
        std::max(std::min(right_edge + 12.0F + button_gap,
                          width - top_padding_right - saved_width -
                              saved_margin_right - group_width),
                 page_padding_x + back_button_width(frame) + 12.0F);

    const rect scene_button{
        .x = buttons_left,
        .y = 14.0F,
        .w = preview_width,
        .h = row_height,
    };

    if (chrome_button(frame, widget_key("script-preview-scene"), scene_button,
                      preview_scene_label, alpha,
                      {.enabled = preview_scene_ready})) {
        begin_script_preview(game, true);
    }

    const rect script_button{
        .x = scene_button.right() + button_gap,
        .y = 14.0F,
        .w = preview_width,
        .h = row_height,
    };

    if (chrome_button(frame, widget_key("script-preview-script"), script_button,
                      preview_script_label, alpha,
                      {.enabled = preview_script_ready})) {
        begin_script_preview(game, false);
    }

    if (export_supported) {
        const rect export_button{
            .x = script_button.right() + button_gap,
            .y = 14.0F,
            .w = preview_width,
            .h = row_height,
        };

        if (chrome_button(frame, widget_key("script-export-video"),
                          export_button, export_label, alpha,
                          {.enabled = export_ready})) {
            ui::script_export::open_settings(game);
        }
    }

    if (preview) {
        const rect stop_button{
            .x = (export_supported ? script_button.right() + button_gap +
                                         preview_width + button_gap
                                   : script_button.right() + button_gap),
            .y = 14.0F,
            .w = stop_width,
            .h = row_height,
        };

        if (chrome_button(
                frame, widget_key("script-preview-stop"), stop_button,
                engine::i18n::tr(engine::i18n::key::scriptStopPreview),
                alpha)) {
            end_script_preview(game);
        }
    }

    saved_style.tint =
        engine::ui::theme::secondary.scaled_alpha(alpha * state.saved.current);

    frame.text->draw(
        *frame.draw, saved,
        {.x = saved_left, .y = 14.0F, .w = saved_width, .h = row_height},
        saved_style);
}

void draw_bars(core::state &game, frame_state &frame, script_state &state,
               float alpha) {
    const rect bar = editor_bars(frame);

    frame.draw->fill(
        bar, engine::ui::theme::panel.with_alpha(0xE8).scaled_alpha(alpha));

    frame.draw->fill(
        {.x = bar.x, .y = bar.bottom() - 1.0F, .w = bar.w, .h = 1.0F},
        engine::ui::theme::border.scaled_alpha(alpha));

    draw_bar_row(game, frame, state, alpha, bar.y + 8.0F, true);
    draw_bar_row(game, frame, state, alpha, bar.y + 56.0F, false);
}
} // namespace manotete::game::ui::script_edit
