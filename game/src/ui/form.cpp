#include "manotete/game/ui/form.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
namespace {
void clear_inline_message(std::span<char> message) {
    if (!message.empty()) {
        message.front() = '\0';
    }
}
} // namespace

std::string rename_error_text(std::string_view reason, std::string_view name) {
    return engine::i18n::format(reason, name);
}

void ui::screen_host::report_name_error(std::string_view title_key,
                                        std::string_view reason,
                                        std::string_view name) const {
    core::game &game = owner();

    game.screens_ui().show_error(std::string(engine::i18n::tr(title_key)),
                                 rename_error_text(reason, name));
}

bool ui::screen_host::commit_rename_field(const rename_commit &commit) const {
    core::game &game = owner();
    const std::string typed_text = buffer_text(commit.buffer);
    const std::string_view typed = typed_text;

    if (typed == commit.stored) {
        return false;
    }

    const std::string value(engine::core::trim_ascii(typed));

    if (value == commit.stored_name && value == commit.stored_id) {
        store_text(commit.buffer, commit.stored_name);
        return false;
    }

    const std::string old_id(commit.stored_id);
    const std::string_view failure = commit.rename(value);

    if (!failure.empty()) {
        clear_inline_message(commit.inline_message);
        store_text(commit.buffer, commit.stored_name);
        game.screens_ui().report_name_error(commit.title_key, failure, value);
        return false;
    }

    clear_inline_message(commit.inline_message);

    if (commit.succeeded != nullptr) {
        commit.succeeded(old_id);
    }

    return true;
}

row_boxes split_row(const rect &area, float top, row_share share) {
    const float label_width = area.w * share.value;

    return {
        .label =
            {
                .x = area.x,
                .y = top,
                .w = label_width,
                .h = engine::ui::row_height,
            },
        .control =
            {
                .x = area.x + label_width,
                .y = top,
                .w = area.w - label_width,
                .h = engine::ui::row_height,
            },
    };
}

namespace {
constexpr float toggle_checkbox_size = 24.0F;
} // namespace

bool form_helpers::toggle_row(frame &frame, const row_boxes &row,
                              const toggle_row_look &look) {
    screen_helpers::field_label(frame, row.label, look.label, look.opacity,
                                look.caption_shift);

    const rect band{
        .x = row.label.x,
        .y = row.label.y,
        .w = row.label.w + row.control.w,
        .h = row.label.h,
    };

    const bool toggled = frame.buttons().pressable(
        look.row_id, band, frame.state(look.row_id), look.enabled);

    const bool shown = toggled ? !look.value : look.value;

    const rect box{
        .x = row.control.x,
        .y = row.control.y + ((row.control.h - toggle_checkbox_size) * 0.5F),
        .w = toggle_checkbox_size,
        .h = toggle_checkbox_size,
    };

    frame.buttons().checkbox(look.box_id, box, shown, true, look.opacity);

    return toggled;
}

void form_helpers::section_title(frame &frame, const rect &area, float top,
                                 std::string_view text) {
    const engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::section_size, engine::ui::theme::body_text,
        engine::ui::text_align::Left, section_height,
        engine::ui::font_face::Title);

    frame.surfaces().text().draw(frame.surfaces().draw(), text,
                                 {
                                     .x = area.x + 13.0F,
                                     .y = top,
                                     .w = area.w - 13.0F,
                                     .h = section_height,
                                 },
                                 style);
}

rect contain_box(const rect &box, float aspect) {
    if (aspect <= 0.0F || box.empty()) {
        return box;
    }

    const float box_aspect = box.w / box.h;

    if (box_aspect > aspect) {
        const float width = box.h * aspect;

        return {
            .x = box.x + ((box.w - width) * 0.5F),
            .y = box.y,
            .w = width,
            .h = box.h,
        };
    }

    const float height = box.w / aspect;

    return {
        .x = box.x,
        .y = box.y + ((box.h - height) * 0.5F),
        .w = box.w,
        .h = height,
    };
}

void form_helpers::elided_label(frame &frame, const rect &box,
                                std::string_view text, int size,
                                const engine::ui::color &tint,
                                engine::ui::text_align align) {
    const engine::ui::text_style style =
        engine::ui::make_text_style(size, tint, align, box.h);

    std::string elided;
    frame.surfaces().text().elide(text, style, std::max(0.0F, box.w), elided);

    frame.surfaces().text().draw(frame.surfaces().draw(), elided, box, style);
}

float form_helpers::dropdown_reveal(frame &frame, widget_id id, bool open) {
    engine::ui::widget_state &state = frame.state(id);

    frame.approach(state.reveal, engine::ui::glide{
                                     .target = open ? 1.0F : 0.0F,
                                     .speed = 14.0F,
                                 });

    return state.reveal;
}

engine::ui::text_input_result
form_helpers::password_field(frame &frame, widget_id id, const rect &box,
                             std::string &text, std::size_t max_length,
                             float opacity) {
    return frame.text_fields().text_input(id, box, text, max_length, true,
                                          opacity);
}

void dropdown_detail::clamp_selected(dropdown_state &state, std::size_t count) {
    if (!state.selected.has_value() || *state.selected >= count) {
        state.selected = 0;
    }
}

void dropdown_detail::field_value(frame &frame, widget_id id,
                                  const rect &value_box, std::string_view shown,
                                  dropdown_state &state, bool enabled,
                                  float opacity) {
    frame.dropdowns().dropdown_button(id, value_box, shown, state.open, enabled,
                                      opacity);
}

std::optional<std::size_t> form_helpers::dropdown_animated(
    frame &frame, widget_id id, const rect &value_box,
    const std::shared_ptr<const std::vector<std::string>> &options,
    dropdown_state &state, float opacity) {
    const std::size_t count = options == nullptr ? 0 : options->size();

    return dropdown_detail::animate(
        frame, id, value_box, count, state,
        [&frame, id, value_box, options, opacity,
         selected = state.selected](float reveal, bool appear) {
            frame.deferred().queue_popup([&frame, id, value_box, options,
                                          reveal, opacity, selected, appear] {
                frame.dropdowns().dropdown_panel(id, value_box, *options,
                                                 reveal, opacity,
                                                 selected.value_or(0), appear);
            });
        });
}

std::optional<std::size_t>
form_helpers::dropdown_animated(frame &frame, widget_id id,
                                const rect &value_box,
                                const std::vector<std::string> &options,
                                dropdown_state &state, float opacity) {
    return dropdown_detail::animate(
        frame, id, value_box, options.size(), state,
        [&frame, id, value_box, &options, opacity,
         selected = state.selected](float reveal, bool appear) {
            const std::shared_ptr<const std::vector<std::string>> owned =
                std::make_shared<const std::vector<std::string>>(options);

            frame.deferred().queue_popup([&frame, id, value_box, owned, reveal,
                                          opacity, selected, appear] {
                frame.dropdowns().dropdown_panel(id, value_box, *owned, reveal,
                                                 opacity, selected.value_or(0),
                                                 appear);
            });
        });
}

namespace {
/// Where a dropdown field's option list lives this frame. Exactly one member is
/// set: `live` or `borrowed` when the field has the list every frame, `source`
/// when only the visible panel needs it, which then draws its button through
/// `dropdown_look::shown` because no list exists on the idle frames.
struct dropdown_lists {
    std::shared_ptr<const std::vector<std::string>> live;

    const std::vector<std::string> *borrowed = nullptr;

    std::function<std::shared_ptr<const std::vector<std::string>>()> source;
};

/// Frame-drawing and state-mutating helpers for the form module.
struct form_local {
    static void dropdown_frame(frame &frame, widget_id id,
                               const rect &value_box,
                               const dropdown_lists &lists,
                               dropdown_state &state,
                               const std::function<void(int)> &on_pick,
                               panel_block *covered, const dropdown_look &look);
};

void form_local::dropdown_frame(frame &frame, widget_id id,
                                const rect &value_box,
                                const dropdown_lists &lists,
                                dropdown_state &state,
                                const std::function<void(int)> &on_pick,
                                panel_block *covered,
                                const dropdown_look &look) {
    const bool panel_shown = state.open || frame.state(id).reveal > 0.0F;

    std::shared_ptr<const std::vector<std::string>> shared = lists.live;

    if (shared == nullptr && lists.borrowed == nullptr && panel_shown) {
        shared = lists.source == nullptr ? nullptr : lists.source();
    }

    const std::vector<std::string> *items =
        shared != nullptr ? shared.get() : lists.borrowed;

    if (items != nullptr && items->empty()) {
        return;
    }

    if (items != nullptr) {
        dropdown_detail::clamp_selected(state, items->size());
    } else if (look.shown == nullptr) {
        return;
    }

    dropdown_detail::field_value(
        frame, id, value_box,
        look.shown ? look.shown(static_cast<int>(state.selected.value_or(0)))
                   : items->at(state.selected.value_or(0)),
        state, look.enabled, look.opacity);

    if (items == nullptr) {
        if (!state.open) {
            return;
        }

        shared = lists.source == nullptr ? nullptr : lists.source();

        if (shared == nullptr || shared->empty()) {
            return;
        }

        dropdown_detail::clamp_selected(state, shared->size());
        items = shared.get();
    }

    if (covered != nullptr) {
        covered->cover(state.open, value_box, items->size());
    }

    if (look.before_panel != nullptr && !look.before_panel()) {
        return;
    }

    const auto picked =
        shared != nullptr
            ? form_helpers::dropdown_animated(frame, id, value_box, shared,
                                              state, look.opacity)
            : form_helpers::dropdown_animated(frame, id, value_box, *items,
                                              state, look.opacity);

    if (picked.has_value()) {
        on_pick(static_cast<int>(*picked));
    }
}
} // namespace

void form_helpers::dropdown_field(
    frame &frame, widget_id id, const rect &value_box,
    const std::shared_ptr<const std::vector<std::string>> &options,
    dropdown_state &state, const std::function<void(int)> &on_pick,
    bool enabled, float opacity) {
    form_local::dropdown_frame(frame, id, value_box,
                               {
                                   .live = options,
                                   .borrowed = nullptr,
                                   .source = {},
                               },
                               state, on_pick, nullptr,
                               {
                                   .shown = {},
                                   .before_panel = {},
                                   .enabled = enabled,
                                   .opacity = opacity,
                               });
}

void form_helpers::dropdown_field(frame &frame, widget_id id,
                                  const rect &value_box,
                                  const std::vector<std::string> &options,
                                  dropdown_state &state,
                                  const std::function<void(int)> &on_pick,
                                  bool enabled, float opacity) {
    form_local::dropdown_frame(frame, id, value_box,
                               {
                                   .live = {},
                                   .borrowed = &options,
                                   .source = {},
                               },
                               state, on_pick, nullptr,
                               {
                                   .shown = {},
                                   .before_panel = {},
                                   .enabled = enabled,
                                   .opacity = opacity,
                               });
}

void form_helpers::dropdown_field(
    frame &frame, widget_id id, const rect &value_box,
    const std::shared_ptr<const std::vector<std::string>> &options,
    dropdown_state &state, const std::function<void(int)> &on_pick,
    panel_block *covered, const dropdown_look &look) {
    form_local::dropdown_frame(frame, id, value_box,
                               {
                                   .live = options,
                                   .borrowed = nullptr,
                                   .source = {},
                               },
                               state, on_pick, covered, look);
}

void form_helpers::dropdown_field(frame &frame, widget_id id,
                                  const rect &value_box,
                                  const std::vector<std::string> &options,
                                  dropdown_state &state,
                                  const std::function<void(int)> &on_pick,
                                  panel_block *covered,
                                  const dropdown_look &look) {
    form_local::dropdown_frame(frame, id, value_box,
                               {
                                   .live = {},
                                   .borrowed = &options,
                                   .source = {},
                               },
                               state, on_pick, covered, look);
}

void form_helpers::dropdown_field(
    frame &frame, widget_id id, const rect &value_box,
    std::function<std::shared_ptr<const std::vector<std::string>>()> source,
    dropdown_state &state, const std::function<void(int)> &on_pick,
    panel_block *covered, const dropdown_look &look) {
    form_local::dropdown_frame(frame, id, value_box,
                               {
                                   .live = {},
                                   .borrowed = nullptr,
                                   .source = std::move(source),
                               },
                               state, on_pick, covered, look);
}

rect form_helpers::dialog_panel(frame &frame, const rect &box,
                                std::string_view title, float opacity) {
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    frame.surfaces().panel_surface(box,
                                   {
                                       .face = engine::ui::theme::dialog,
                                       .line = engine::ui::theme::border_strong,
                                   },
                                   alpha);

    const float inset = dialog_padding + engine::ui::theme::stroke;
    const float content_x = box.x + inset;
    const float content_w = box.w - (inset * 2.0F);
    const float title_top = box.y + inset;

    engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::section_size,
        engine::ui::theme::body_text.scaled_alpha(alpha),
        engine::ui::text_align::Left, dialog_title_height,
        engine::ui::font_face::Title);

    frame.surfaces().text().draw(frame.surfaces().draw(), title,
                                 {
                                     .x = content_x,
                                     .y = title_top,
                                     .w = content_w,
                                     .h = dialog_title_height,
                                 },
                                 style);

    const float line_y = title_top + dialog_title_height + dialog_title_padding;

    frame.surfaces().divider_h({.x = content_x, .y = line_y}, content_w,
                               engine::ui::theme::border, alpha);

    const float top = box.y + dialog_content_top;

    return {
        .x = content_x,
        .y = top,
        .w = content_w,
        .h = box.bottom() - inset - top,
    };
}

dialog_action form_helpers::dialog_footer(frame &frame, const rect &area,
                                          dialog_labels labels,
                                          dialog_look look,
                                          widget_id confirm_id,
                                          widget_id cancel_id) {
    const float gap = 8.0F;

    const float width = (area.w - gap) * 0.5F;

    engine::ui::button_style primary;
    primary.primary = look.confirm_primary && !look.confirm_danger;
    primary.danger = look.confirm_danger;
    primary.disabled = !look.confirm_enabled;
    primary.alpha = look.opacity;

    if (frame.buttons().button(
            confirm_id, {.x = area.x, .y = area.y, .w = width, .h = area.h},
            labels.confirm, primary)) {
        return dialog_action::Confirm;
    }

    engine::ui::button_style secondary;
    secondary.alpha = look.opacity;

    if (frame.buttons().button(
            cancel_id,
            {.x = area.x + width + gap, .y = area.y, .w = width, .h = area.h},
            labels.cancel, secondary)) {
        return dialog_action::Cancel;
    }

    return dialog_action::None;
}

bool form_helpers::dialog_confirmed(frame &frame, bool confirm_button) {
    return confirm_button || enter_pressed(frame);
}

bool form_helpers::dialog_cancelled(frame &frame, bool cancel_button) {
    return cancel_button || escape_pressed(frame);
}
} // namespace manotete::game::ui
