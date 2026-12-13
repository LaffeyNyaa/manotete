#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/state.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/** `text` without the surrounding whitespace, so a name of only spaces is
    rejected like an empty one. */
std::string trim_space(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t\r\n");

    if (begin == std::string_view::npos) {
        return {};
    }

    const std::size_t end = text.find_last_not_of(" \t\r\n");

    return std::string(text.substr(begin, end - begin + 1));
}
} // namespace

void draw_rename_dialog(core::state &game, frame_state &frame,
                        recording_manager_state &state) {
    state.rename_modal.target = state.rename_open ? 1.0f : 0.0f;

    const float alpha = engine::ui::modal_alpha(state.rename_modal.current);

    const bool ready = !frame.blocked && state.rename_open &&
                       state.rename_modal.current >= 1.0f;

    const float height = dialog_content_top + row_gap + engine::ui::row_height +
                         dialog_footer_gap + theme::modal_footer_height +
                         dialog_padding + theme::stroke;

    const rect box{
        .x = (static_cast<float>(frame.dp_width) - dialog_width) * 0.5f,
        .y = (static_cast<float>(frame.dp_height) - height) * 0.5f,
        .w = dialog_width,
        .h = height,
    };

    const engine::ui::modal_scope guard{frame, alpha, !ready};

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(key::recordingRenameTitle), alpha);

    const rect field{
        .x = content.x,
        .y = content.y + row_gap,
        .w = content.w,
        .h = engine::ui::row_height,
    };

    const widget_id field_id = widget_key("recording-rename-input");

    if (state.name_focus && ready) {
        frame.focus_id = field_id;
        state.name_focus = false;
    }

    const engine::ui::text_input_result result =
        text_field(frame, field_id, field, game.field_texts, state.name,
                   state.name.size() - 1, alpha);

    const std::string name =
        trim_space(buffer_text(state.name.data(), state.name.size()));

    const rect footer{
        .x = content.x,
        .y = content.bottom() - theme::modal_footer_height,
        .w = content.w,
        .h = theme::modal_footer_height,
    };

    const dialog_action action =
        dialog_footer(frame, footer,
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

    if (dialog_cancelled(frame, resolved == dialog_action::Cancel)) {
        state.rename_open = false;
        state.rename_modal.target = 0.0f;
        frame.focus_id = 0;

        return;
    }

    if (resolved != dialog_action::Confirm) {
        return;
    }

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    if (state.selected < entries.size()) {
        game.recordings->rename(state.selected, name);
        state.pending_action = recording_manager_state::action::Rename;
    }

    state.rename_open = false;
    state.rename_modal.target = 0.0f;
}

void draw_delete_dialog(core::state &game, frame_state &frame,
                        recording_manager_state &state) {
    state.delete_modal.target = state.delete_open ? 1.0f : 0.0f;

    const float alpha = std::clamp(state.delete_modal.current, 0.0f, 1.0f);

    const bool ready = !frame.blocked && state.delete_open &&
                       state.delete_modal.current >= 1.0f;

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    std::string body;

    if (state.selected < entries.size()) {
        body = engine::i18n::format(key::recordingDeleteBody,
                                    entries.at(state.selected).name.c_str());
    }

    const card_dialog_action action =
        draw_delete_modal(frame, alpha, ready, body);

    if (action == card_dialog_action::Confirm) {
        if (state.selected < entries.size()) {
            game.recordings->remove(state.selected);
            state.pending_action = recording_manager_state::action::Delete;
        }

        core::sync_menu_background_library(game);

        state.delete_open = false;
        state.delete_modal.target = 0.0f;
    } else if (action == card_dialog_action::Cancel) {
        state.delete_open = false;
        state.delete_modal.target = 0.0f;
    }
}
} // namespace manotete::game::ui
