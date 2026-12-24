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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_edit {
namespace {
/// Pure horizontal measurements of one script edit bar row.
struct bar_row_layout {
    float nav_width = 0.0F;
    float readout_width = 0.0F;
    float x = 0.0F;
    std::array<float, 6> op_widths{};
};

/// Pure horizontal measurements of the top bar buttons and saved readout.
struct top_bar_layout {
    float saved_width = 0.0F;
    float saved_left = 0.0F;
    float preview_width = 0.0F;
    float stop_width = 0.0F;
    float buttons_left = 0.0F;
    bool export_supported = false;
    bool preview = false;
    bool export_ready = false;
    bool preview_scene_ready = false;
    bool preview_script_ready = false;
};

/// The three horizontal anchors the top bar layout measures against, bundled
/// so adjacent floats cannot trade places at a call site.
struct top_bar_geometry {
    float right_edge;
    float saved_width;
    float width;
};

/// State-mutating UI helpers for the script edit bars module.
struct script_edit_bars_local {
    static bar_row_layout measure_bar_row(const frame &frame,
                                          const text_style &readout_style,
                                          std::string_view readout);

    static void apply_nav_prev(core::game &game, script_state &state,
                               bool scene_row);

    static void apply_nav_next(core::game &game, script_state &state,
                               bool scene_row);

    static void draw_bar_ops(core::game &game, frame &frame,
                             script_state &state, float alpha, float y,
                             bool scene_row, const bar_row_layout &layout,
                             const std::array<std::string_view, 6> &labels,
                             const std::array<bool, 6> &enabled);

    static top_bar_layout measure_top_bar(const frame &frame, core::game &game,
                                          const script_state &state,
                                          const top_bar_geometry &geometry);

    static void draw_top_buttons(core::game &game, frame &frame, float alpha,
                                 const top_bar_layout &layout);

    static void draw_back_and_title(core::game &game, frame &frame, float alpha,
                                    float &right_edge);

    static void draw_bar_row(core::game &game, frame &frame,
                             script_state &state, float alpha, float y,
                             bool scene_row);
};
} // namespace
} // namespace manotete::game::ui::script_edit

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
/// @param frame Current UI frame whose surface draws the widgets.
/// @return Computed value in the units of the surrounding layout.
float back_button_width(const frame &frame) {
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
            label_key_text(label_key_seed(), engine::i18n::locale::language());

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

bar_row_layout
script_edit_bars_local::measure_bar_row(const frame &frame,
                                        const text_style &readout_style,
                                        std::string_view readout) {
    bar_row_layout layout;
    layout.nav_width = button_width(frame, "<", {.size = 18, .padding = 10.0F});

    layout.readout_width =
        frame.surfaces().text().measure(readout, readout_style);

    std::ranges::transform(
        std::array<std::string_view, 6>{
            engine::i18n::tr(engine::i18n::key::commonAdd),
            engine::i18n::tr(engine::i18n::key::scriptInsert),
            engine::i18n::tr(engine::i18n::key::scriptActionDuplicate),
            engine::i18n::tr(engine::i18n::key::commonDelete),
            engine::i18n::tr(engine::i18n::key::scriptMoveUp),
            engine::i18n::tr(engine::i18n::key::scriptMoveDown),
        },
        layout.op_widths.begin(), [&frame](std::string_view label) {
            return button_width(frame, label, {.size = 15, .padding = 10.0F});
        });

    const float total =
        6.0F + layout.nav_width + 6.0F + layout.readout_width + 12.0F + 6.0F +
        layout.nav_width +
        std::accumulate(
            layout.op_widths.begin(), layout.op_widths.end(), 0.0F,
            [](float sum, float width) { return sum + width + 6.0F; });

    // A bar narrower than the row keeps its left edge at the page margin.
    layout.x = std::max(
        page_padding_x,
        ((static_cast<float>(frame.metrics().dp_width()) - total) * 0.5F) +
            6.0F + bar_row_indent);

    return layout;
}

void script_edit_bars_local::apply_nav_prev(core::game &game,
                                            script_state &state,
                                            bool scene_row) {
    if (scene_row) {
        --state.scene_index;
        state.line_index = 0;
    } else if (state.line_index > 0) {
        --state.line_index;
    }

    state.text_scene = std::nullopt;
    state.text_line = std::nullopt;
    game.script_ui().reset_column_scroll();
}

void script_edit_bars_local::apply_nav_next(core::game &game,
                                            script_state &state,
                                            bool scene_row) {
    if (scene_row) {
        ++state.scene_index;
        state.line_index = 0;
    } else {
        ++state.line_index;
    }

    state.text_scene = std::nullopt;
    state.text_line = std::nullopt;
    game.script_ui().reset_column_scroll();
}

void script_edit_bars_local::draw_bar_ops(
    core::game &game, frame &frame, script_state &state, float alpha, float y,
    bool scene_row, const bar_row_layout &layout,
    const std::array<std::string_view, 6> &labels,
    const std::array<bool, 6> &enabled) {
    static constexpr std::array<edit_op, 6> ops{
        edit_op::Add,    edit_op::Insert, edit_op::Duplicate,
        edit_op::Delete, edit_op::Up,     edit_op::Down,
    };

    float x = layout.x + layout.nav_width + 6.0F + layout.readout_width + 12.0F;

    for (std::size_t item = 0; item < labels.size(); ++item) {
        const float width = layout.op_widths.at(item);

        const widget_id id =
            widget_key("script-op", item + (scene_row ? 0U : 8U));

        if (script_edit::script_edit_chrome_helpers::chrome_button(
                frame, id, {.x = x, .y = y, .w = width, .h = bar_height},
                labels.at(item), alpha,
                {.enabled = enabled.at(item), .size = 15})) {
            if (scene_row) {
                game.script_ui().run_scene_op(ops.at(item));
            } else {
                game.script_ui().run_line_op(ops.at(item));
            }
        }

        x += width + 6.0F;
    }

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, widget_key("script-scene-next", scene_row ? 0U : 1U),
            {.x = x + 6.0F, .y = y, .w = layout.nav_width, .h = nav_height},
            ">", alpha, {.enabled = enabled.at(5)})) {
        apply_nav_next(game, state, scene_row);
    }
}

top_bar_layout
script_edit_bars_local::measure_top_bar(const frame &frame, core::game &game,
                                        const script_state &state,
                                        const top_bar_geometry &geometry) {
    const float right_edge = geometry.right_edge;
    const float saved_width = geometry.saved_width;
    const float width = geometry.width;
    top_bar_layout layout;
    layout.preview = state.preview_active;
    layout.export_supported = video::export_job::supported();

    layout.export_ready = !layout.preview &&
                          !ui::script_export::settings_open(game) &&
                          state.video_export.job == nullptr;

    layout.preview_scene_ready =
        !layout.preview && game.script_ui().preview_available(true);

    layout.preview_script_ready =
        !layout.preview && game.script_ui().preview_available(false);

    layout.saved_width = saved_width;

    layout.saved_left =
        width - top_padding_right - saved_width - saved_margin_right;

    const std::string_view preview_scene_label =
        engine::i18n::tr(engine::i18n::key::scriptPreviewScene);

    const std::string_view preview_script_label =
        engine::i18n::tr(engine::i18n::key::scriptPreviewScript);

    const std::string_view export_label =
        engine::i18n::tr(engine::i18n::key::scriptExportVideo);

    layout.preview_width = button_width(frame, preview_scene_label);

    layout.preview_width = std::max(layout.preview_width,
                                    button_width(frame, preview_script_label));

    if (layout.export_supported) {
        layout.preview_width =
            std::max(layout.preview_width, button_width(frame, export_label));
    }

    layout.stop_width = button_width(
        frame, engine::i18n::tr(engine::i18n::key::scriptStopPreview));

    const float group_width =
        (layout.preview ? layout.stop_width + button_gap : 0.0F) +
        (layout.export_supported
             ? (layout.preview_width * 3.0F) + (button_gap * 2.0F)
             : (layout.preview_width * 2.0F) + button_gap);

    // Keep preview, export and stop reachable on a short bar without covering
    // the back button.
    layout.buttons_left =
        std::max(std::min(right_edge + 12.0F + button_gap,
                          width - top_padding_right - saved_width -
                              saved_margin_right - group_width),
                 page_padding_x + back_button_width(frame) + 12.0F);

    return layout;
}

void script_edit_bars_local::draw_top_buttons(core::game &game, frame &frame,
                                              float alpha,
                                              const top_bar_layout &layout) {
    const std::string_view preview_scene_label =
        engine::i18n::tr(engine::i18n::key::scriptPreviewScene);

    const std::string_view preview_script_label =
        engine::i18n::tr(engine::i18n::key::scriptPreviewScript);

    const std::string_view export_label =
        engine::i18n::tr(engine::i18n::key::scriptExportVideo);

    const rect scene_button{
        .x = layout.buttons_left,
        .y = 14.0F,
        .w = layout.preview_width,
        .h = row_height,
    };

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, widget_key("script-preview-scene"), scene_button,
            preview_scene_label, alpha,
            {.enabled = layout.preview_scene_ready})) {
        game.script_ui().begin_script_preview(true);
    }

    const rect script_button{
        .x = scene_button.right() + button_gap,
        .y = 14.0F,
        .w = layout.preview_width,
        .h = row_height,
    };

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, widget_key("script-preview-script"), script_button,
            preview_script_label, alpha,
            {.enabled = layout.preview_script_ready})) {
        game.script_ui().begin_script_preview(false);
    }

    if (layout.export_supported) {
        const rect export_button{
            .x = script_button.right() + button_gap,
            .y = 14.0F,
            .w = layout.preview_width,
            .h = row_height,
        };

        if (script_edit::script_edit_chrome_helpers::chrome_button(
                frame, widget_key("script-export-video"), export_button,
                export_label, alpha, {.enabled = layout.export_ready})) {
            game.script_work_ui().open_settings();
        }
    }

    if (layout.preview) {
        const float stop_x = layout.export_supported
                                 ? script_button.right() + button_gap +
                                       layout.preview_width + button_gap
                                 : script_button.right() + button_gap;

        const rect stop_button{
            .x = stop_x,
            .y = 14.0F,
            .w = layout.stop_width,
            .h = row_height,
        };

        if (script_edit::script_edit_chrome_helpers::chrome_button(
                frame, widget_key("script-preview-stop"), stop_button,
                engine::i18n::tr(engine::i18n::key::scriptStopPreview),
                alpha)) {
            game.script_ui().end_script_preview();
        }
    }
}

void script_edit_bars_local::draw_back_and_title(core::game &game, frame &frame,
                                                 float alpha,
                                                 float &right_edge) {
    const float back_width = back_button_width(frame);

    const rect back_box{
        .x = page_padding_x,
        .y = 12.0F,
        .w = back_width,
        .h = 40.0F,
    };

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, widget_key("script-back"), back_box,
            engine::i18n::tr(engine::i18n::key::commonBack), alpha)) {
        (void)game.script_ui().escape();
    }

    const float title_left = back_box.right() + 12.0F;

    const std::string_view title =
        engine::i18n::tr(engine::i18n::key::scriptEditorTitle);

    const text_style style = make_text_style(
        engine::ui::theme::title_size,
        engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        back_box.h, engine::ui::font_face::Title);

    const float title_width = frame.surfaces().text().measure(title, style);

    frame.surfaces().text().draw(frame.surfaces().draw(), title,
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
/// @param state Read-only state consulted for this frame.
/// @param script Script document being edited or exported.
/// @param scene Scene identifier selecting the displayed scene.
/// @param scene_row True to enable scene row; false to leave it off.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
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
/// @param index Zero-based index into the surrounding list.
/// @param scene_row True to enable scene row; false to leave it off.
/// @param count Number of entries or repetitions requested; zero produces none.
/// @param script Script document being edited or exported.
/// @param scene Scene identifier selecting the displayed scene.
/// @return True when the operation succeeded; false on refusal or failure.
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

void script_edit_bars_local::draw_bar_row(core::game &game, frame &frame,
                                          script_state &state, float alpha,
                                          float y, bool scene_row) {
    data::script_document *script = game.script_ui().current_script();
    const data::script_scene_entry *scene = game.script_ui().selected_scene();

    const std::string &readout =
        bar_readout_text(state, script, scene, scene_row);

    const std::size_t index = scene_row ? state.scene_index : state.line_index;

    std::size_t count = 0;

    if (scene_row) {
        if (script != nullptr) {
            count = script->scenes.size();
        }
    } else if (scene != nullptr) {
        count = scene->lines.size();
    }

    const std::array<std::string_view, 6> op_labels{
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::scriptInsert),
        engine::i18n::tr(engine::i18n::key::scriptActionDuplicate),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::scriptMoveUp),
        engine::i18n::tr(engine::i18n::key::scriptMoveDown),
    };

    const std::array<bool, 6> enabled =
        enabled_ops(index, scene_row, count, script, scene);

    const text_style readout_style = make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        bar_height, engine::ui::font_face::Title);

    const bar_row_layout layout =
        measure_bar_row(frame, readout_style, readout);

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, widget_key("script-scene-prev", scene_row ? 0U : 1U),
            {.x = layout.x, .y = y, .w = layout.nav_width, .h = nav_height},
            "<", alpha, {.enabled = index > 0})) {
        apply_nav_prev(game, state, scene_row);
    }

    frame.surfaces().text().draw(
        frame.surfaces().draw(), readout,
        {
            .x = layout.x + layout.nav_width + 6.0F + readout_indent,
            .y = y + 3.0F,
            .w = layout.readout_width,
            .h = bar_height,
        },
        readout_style);

    draw_bar_ops(game, frame, state, alpha, y, scene_row, layout, op_labels,
                 enabled);
}
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_top_bar(frame &frame, script_state &state,
                                      float alpha) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const rect bar = editor_top_bar(frame);

    frame.surfaces().draw().fill(
        bar, engine::ui::theme::panel.with_alpha(0xE8).scaled_alpha(alpha));

    frame.surfaces().draw().fill(
        {.x = bar.x, .y = bar.bottom() - 1.0F, .w = bar.w, .h = 1.0F},
        engine::ui::theme::border.scaled_alpha(alpha));

    float right_edge = 0.0F;
    script_edit_bars_local::draw_back_and_title(game, frame, alpha, right_edge);

    text_style saved_style =
        make_text_style(engine::ui::theme::small_size,
                        engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, row_height);

    const std::string_view saved =
        engine::i18n::tr(engine::i18n::key::scriptSaved);

    const float saved_width =
        frame.surfaces().text().measure(saved, saved_style);

    const top_bar_layout layout = script_edit_bars_local::measure_top_bar(
        frame, game, state,
        {.right_edge = right_edge, .saved_width = saved_width, .width = bar.w});

    script_edit_bars_local::draw_top_buttons(game, frame, alpha, layout);

    saved_style.tint =
        engine::ui::theme::secondary.scaled_alpha(alpha * state.saved.current);

    frame.surfaces().text().draw(frame.surfaces().draw(), saved,
                                 {
                                     .x = layout.saved_left,
                                     .y = 14.0F,
                                     .w = layout.saved_width,
                                     .h = row_height,
                                 },
                                 saved_style);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_bars(frame &frame, script_state &state,
                                   float alpha) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const rect bar = editor_bars(frame);

    frame.surfaces().draw().fill(
        bar, engine::ui::theme::panel.with_alpha(0xE8).scaled_alpha(alpha));

    frame.surfaces().draw().fill(
        {.x = bar.x, .y = bar.bottom() - 1.0F, .w = bar.w, .h = 1.0F},
        engine::ui::theme::border.scaled_alpha(alpha));

    script_edit_bars_local::draw_bar_row(game, frame, state, alpha,
                                         bar.y + 8.0F, true);

    script_edit_bars_local::draw_bar_row(game, frame, state, alpha,
                                         bar.y + 56.0F, false);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
