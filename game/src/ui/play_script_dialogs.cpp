#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/// The margin the dialogs keep from the screen edge, the same one the script
/// window uses, so both modal boxes shrink alike on a small screen.
constexpr float script_window_margin = 24.0F;

constexpr float script_add_dialog_width = 480.0F;
constexpr float script_add_dialog_height = 188.0F;

constexpr float script_delete_dialog_width = 480.0F;
constexpr float script_delete_dialog_height = 200.0F;

/// Fills `view::script_library_options` from this machine's library, minus the
/// scripts the room already holds or this machine is still uploading, so the
/// add dialog only offers names that can be added. The dialog rebuilds the
/// list when it opens, because the library cannot change while the room exists.
void refresh_library_options(play_state &state, play::driver &driver) {
    std::vector<std::string> options = driver.script_library();
    const std::vector<play::script_entry> added = driver.script_added();

    std::erase_if(options, [&added](const std::string &name) {
        return std::ranges::any_of(added,
                                   [&name](const play::script_entry &entry) {
                                       return entry.name == name;
                                   });
    });

    if (!state.script_add_choice.empty() &&
        std::ranges::find(options, state.script_add_choice) == options.end()) {
        state.script_add_choice.clear();
    }

    state.script_library_options =
        std::make_shared<const std::vector<std::string>>(std::move(options));
}

/// The dropdown index of `choice`, zero when the library is empty.
int library_choice_index(const play_state &state) {
    const std::vector<std::string> &options = *state.script_library_options;

    const auto found = std::ranges::find(options, state.script_add_choice);

    if (found == options.end()) {
        return 0;
    }

    return static_cast<int>(found - options.begin());
}
} // namespace

/// Whether the panel is fully open and settled, so its controls may react.
bool script_ready(const fade &panel, bool open) {
    return open && panel.revealed();
}

void draw_script_add_modal(core::state &game, frame_state &frame,
                           play_state &state, bool open) {
    const float opacity = state.script_add.alpha();

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script_add, open);

    const dialog_window shell{frame,
                              {
                                  .width = script_add_dialog_width,
                                  .height = script_add_dialog_height,
                                  .margin = script_window_margin,
                              },
                              engine::i18n::tr(key::playScriptAddTitle),
                              opacity,
                              ready};

    const rect area = shell.content();

    // Rebuilt here rather than every frame: the dialog opens from a click, and
    // the library cannot change while the room exists.
    if (!state.script_library_options) {
        refresh_library_options(state, *driver);
    }

    const std::vector<std::string> &library_options =
        *state.script_library_options;

    if (!library_options.empty()) {
        const int index = library_choice_index(state);

        if (state.script_add_choice.empty()) {
            state.script_add_choice =
                library_options.at(static_cast<std::size_t>(index));
        }
    }

    const rect dropdown_row{
        .x = area.x,
        .y = area.y,
        .w = area.w,
        .h = engine::ui::row_height,
    };

    dropdown_state dropdown;

    dropdown.open = state.script_dropdown_open;

    dropdown.selected = library_choice_index(state);

    if (!library_options.empty()) {
        dropdown_field(
            frame, widget_key("play-script-library"), dropdown_row,
            state.script_library_options, dropdown,
            [&state, &library_options](int picked) {
                state.script_add_choice =
                    library_options.at(static_cast<std::size_t>(picked));
            },
            ready, opacity);
    } else {
        text_style empty_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        frame.text->draw(*frame.draw,
                         engine::i18n::tr(key::playScriptLibraryEmpty),
                         dropdown_row, empty_style);
    }

    state.script_dropdown_open = dropdown.open;

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{
        .x = area.x,
        .y = footer_y,
        .w = area.w,
        .h = theme::modal_footer_height,
    };

    const bool addable =
        !state.script_add_choice.empty() && !library_options.empty();

    const dialog_action action =
        dialog_footer(frame, footer,
                      {
                          .confirm = engine::i18n::tr(key::commonConfirm),
                          .cancel = engine::i18n::tr(key::commonCancel),
                      },
                      {
                          .confirm_primary = true,
                          .confirm_enabled = addable,
                          .opacity = opacity,
                      },
                      widget_key("play-script-add-confirm"),
                      widget_key("play-script-add-cancel"));

    const bool confirmed =
        dialog_confirmed(frame, action == dialog_action::Confirm);

    const bool cancelled =
        dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        state.script_add_open = false;
        state.script_add_choice.clear();
        state.script_dropdown_open = false;
        state.script_library_options.reset();
    } else if (confirmed && ready && addable) {
        driver->submit_script_add(state.script_add_choice);

        state.script_selected = state.script_add_choice;
        state.script_add_open = false;
        state.script_dropdown_open = false;
        state.script_library_options.reset();
        state.script_refresh_delay = 0.0F;
    }
}

void draw_script_delete_modal(core::state &game, frame_state &frame,
                              play_state &state, bool open) {
    const float opacity = state.script_delete.alpha();

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script_delete, open);

    const dialog_window shell{frame,
                              {
                                  .width = script_delete_dialog_width,
                                  .height = script_delete_dialog_height,
                                  .margin = script_window_margin,
                              },
                              engine::i18n::tr(key::playScriptDeleteTitle),
                              opacity,
                              ready};

    const rect area = shell.content();

    text_style question_style = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, 0.0F);

    question_style.wrap = true;

    const std::string_view question =
        engine::i18n::tr(key::playScriptDeleteConfirm);

    const float question_height =
        frame.text->measure_height(question, question_style, area.w);

    frame.text->draw(
        *frame.draw, question,
        {.x = area.x, .y = area.y, .w = area.w, .h = question_height},
        question_style);

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{
        .x = area.x,
        .y = footer_y,
        .w = area.w,
        .h = theme::modal_footer_height,
    };

    const bool removable = !state.script_selected.empty();

    const dialog_action action =
        dialog_footer(frame, footer,
                      {
                          .confirm = engine::i18n::tr(key::commonDelete),
                          .cancel = engine::i18n::tr(key::commonCancel),
                      },
                      {
                          .confirm_primary = false,
                          .confirm_enabled = removable,
                          .opacity = opacity,
                      },
                      widget_key("play-script-delete-confirm"),
                      widget_key("play-script-delete-cancel"));

    const bool cancelled =
        dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        state.script_delete_open = false;
    } else if (action == dialog_action::Confirm && ready && removable) {
        driver->submit_script_remove(state.script_selected);

        state.script_selected.clear();
        state.script_delete_open = false;
        state.script_refresh_delay = 0.0F;
    }
}
} // namespace manotete::game::ui
