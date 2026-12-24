#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/// `text` without the surrounding whitespace, so a name of only spaces is
/// rejected like an empty one.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string trim_space(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t\r\n");

    if (begin == std::string_view::npos) {
        return {};
    }

    const std::size_t end = text.find_last_not_of(" \t\r\n");

    return std::string(text.substr(begin, end - begin + 1));
}
} // namespace

void ui::lobby_host::draw_rename_dialog(frame &frame,
                                        recording_manager_state &state) const {
    core::game &game = owner();
    state.rename_modal.sync(state.rename_open);

    const float alpha = state.rename_modal.alpha();

    const bool ready = !frame.focus().blocked() && state.rename_open &&
                       state.rename_modal.current >= 1.0F;

    const float height = dialog_content_top + row_gap + engine::ui::row_height +
                         dialog_footer_gap + theme::modal_footer_height +
                         dialog_padding + theme::stroke;

    const dialog_window shell{
        frame,
        {.width = dialog_width, .height = height, .margin = modal_margin},
        engine::i18n::tr(key::recordingRenameTitle),
        alpha,
        ready};

    const rect content = shell.content();

    const rect field{
        .x = content.x,
        .y = content.y + row_gap,
        .w = content.w,
        .h = engine::ui::row_height,
    };

    const widget_id field_id = widget_key("recording-rename-input");

    if (state.name_focus && ready) {
        frame.focus().set_focus_id(field_id);
        state.name_focus = false;
    }

    const engine::ui::text_input_result result =
        screen_helpers::text_field(frame, field_id, field, game.field_texts(),
                                   state.name, state.name.size() - 1, alpha);

    const std::string name = trim_space(buffer_text(state.name));

    const rect footer = shell.footer_box();

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(key::commonOk),
            .cancel = engine::i18n::tr(key::commonCancel),
        },
        {
            .confirm_primary = true,
            .confirm_enabled = !name.empty(),
            .opacity = alpha,
        },
        widget_key("recording-rename-confirm"),
        widget_key("recording-rename-cancel"));

    if (!ready) {
        return;
    }

    const dialog_action resolved =
        result.submitted && !name.empty() ? dialog_action::Confirm : action;

    if (form_helpers::dialog_cancelled(frame,
                                       resolved == dialog_action::Cancel)) {
        state.rename_open = false;
        state.rename_modal.sync(false);
        frame.focus().set_focus_id(0);

        return;
    }

    if (resolved != dialog_action::Confirm) {
        return;
    }

    const std::vector<recording::recording_info> &entries =
        game.recordings().library()->entries();

    if (state.selected < entries.size()) {
        game.recordings().library()->rename(state.selected, name);
        state.pending_action = recording_manager_state::action::Rename;
    }

    state.rename_open = false;
    state.rename_modal.sync(false);
}

void ui::lobby_host::draw_delete_dialog(frame &frame,
                                        recording_manager_state &state) const {
    core::game &game = owner();
    state.delete_modal.sync(state.delete_open);

    const float alpha = state.delete_modal.alpha();

    const bool ready = !frame.focus().blocked() && state.delete_open &&
                       state.delete_modal.current >= 1.0F;

    const std::vector<recording::recording_info> &entries =
        game.recordings().library()->entries();

    std::string body;

    if (state.selected < entries.size()) {
        body = engine::i18n::format(key::recordingDeleteBody,
                                    entries.at(state.selected).name);
    }

    const card_dialog_action action =
        cards_helpers::draw_delete_modal(frame, alpha, ready, body);

    if (action == card_dialog_action::Confirm) {
        if (state.selected < entries.size()) {
            game.recordings().library()->remove(state.selected);
            state.pending_action = recording_manager_state::action::Delete;
        }

        game.backdrop().sync_library();

        state.delete_open = false;
        state.delete_modal.sync(false);
    } else if (action == card_dialog_action::Cancel) {
        state.delete_open = false;
        state.delete_modal.sync(false);
    }
}
} // namespace manotete::game::ui
