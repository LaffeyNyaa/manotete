#include "manotete/game/ui/script_add_dialog.h"

#include <cstddef>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/play_script_panel.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/// The dropdown index of `choice`, zero when the library is empty.
/// @param state Read-only state consulted for this frame.
/// @return Computed count or index.
/// @throws std::bad_alloc when allocating state or buffers.
int library_choice_index(const play_view &state) {
    const std::vector<std::string> &options = *state.script_library_options();
    const auto found = std::ranges::find(options, state.script_add_choice());

    if (found == options.end()) {
        return 0;
    }

    return static_cast<int>(found - options.begin());
}
} // namespace

void script_add_dialog::refresh_library_options(play_view &state,
                                                play::room_driver &driver) {
    // Rebuilt here rather than every frame: the dialog opens from a click, and
    // the library cannot change while the room exists.
    if (!state.script_library_options()) {
        state.script_panel().refresh_library_options(driver);
    }

    const std::vector<std::string> &library_options =
        *state.script_library_options();

    if (library_options.empty()) {
        return;
    }

    const int index = library_choice_index(state);

    if (state.script_add_choice().empty()) {
        state.script_add_choice() =
            library_options.at(static_cast<std::size_t>(index));
    }
}

void script_add_dialog::draw_library_row(frame &frame, play_view &state,
                                         const rect &dropdown_row, bool ready,
                                         float opacity) {
    const std::vector<std::string> &library_options =
        *state.script_library_options();

    dropdown_state dropdown;
    dropdown.open = state.script_dropdown_open();
    dropdown.selected = library_choice_index(state);

    if (!library_options.empty()) {
        form_helpers::dropdown_field(
            frame, widget_key("play-script-library"), dropdown_row,
            state.script_library_options(), dropdown,
            [&state, &library_options](int picked) {
                state.script_add_choice() =
                    library_options.at(static_cast<std::size_t>(picked));
            },
            ready, opacity);
    } else {
        text_style empty_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        frame.surfaces().text().draw(
            frame.surfaces().draw(),
            engine::i18n::tr(key::playScriptLibraryEmpty), dropdown_row,
            empty_style);
    }

    state.script_dropdown_open() = dropdown.open;
}

void script_add_dialog::apply_add_result(frame &frame, play_view &state,
                                         play::room_driver &driver,
                                         dialog_action action, bool ready,
                                         bool addable) {
    const bool confirmed =
        form_helpers::dialog_confirmed(frame, action == dialog_action::Confirm);

    const bool cancelled =
        form_helpers::dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        state.script_add_open() = false;
        state.script_add_choice().clear();
        state.script_dropdown_open() = false;
        state.script_library_options().reset();
    } else if (confirmed && ready && addable) {
        driver.submit_script_add(state.script_add_choice());
        state.script_selected() = state.script_add_choice();
        state.script_add_open() = false;
        state.script_dropdown_open() = false;
        state.script_library_options().reset();
        state.script_refresh_delay() = 0.0F;
    }
}
} // namespace manotete::game::ui::detail
