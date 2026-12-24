#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
namespace {
struct footer_place;
struct presets_modal_metrics;

struct character_edit_presets_modal_local {

    static void draw_presets_body(core::game &game, frame &frame,
                                  data::character &entry, character_state &view,
                                  const rect &content, float body_top,
                                  float body_bottom, float alpha, bool ready,
                                  bool detail_room);

    static void draw_presets_footer(core::game &game, frame &frame,
                                    std::string_view message,
                                    const rect &content,
                                    const footer_place &place, float alpha,
                                    bool ready);

    static void clamp_preset_index(data::character &entry,
                                   character_state &view);

    static presets_modal_metrics measure_presets_modal(frame &frame,
                                                       float ceiling);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float presets_panel_width = 760.0F;
constexpr float list_share = 0.34F;
constexpr float column_gap = 20.0F;
constexpr std::size_t speech_lines = 8;
constexpr std::size_t speech_min_lines = 3;
constexpr float dialog_body_gap = 14.0F;

/// Keeps the selected preset inside the list, which the rows themselves can
/// shrink below the stored selection.
/// @param entry Single element of the caller's collection, read only.
/// @param view View state read and updated for this frame.
void character_edit_presets_modal_local::clamp_preset_index(
    data::character &entry, character_state &view) {
    const std::size_t count = entry.presets.size();

    if (count == 0) {
        view.preset_index = 0;
    } else if (view.preset_index >= count) {
        view.preset_index = count - 1;
    }
}

/// The heights the modal's body is laid out from; the speech box shrinks before
/// the dialog itself does, so the footer never leaves the screen.
struct presets_modal_metrics {
    float line = 0.0F;
    float height = 0.0F;
    float detail_min = 0.0F;
};

presets_modal_metrics
character_edit_presets_modal_local::measure_presets_modal(frame &frame,
                                                          float ceiling) {
    text_style body_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float line = frame.surfaces().text().line_height(body_style);

    text_style wrap_style = body_style;
    wrap_style.wrap = true;
    const float wrapped_line = frame.surfaces().text().line_height(wrap_style);
    const float wrap_gap = std::max(0.0F, wrap_style.line_gap);

    const float default_speech =
        (2.0F * engine::ui::text_box_padding_y) +
        (static_cast<float>(speech_lines) * wrapped_line) +
        (static_cast<float>(speech_lines - 1) * wrap_gap);

    const float min_speech =
        (2.0F * engine::ui::text_box_padding_y) +
        (static_cast<float>(speech_min_lines) * wrapped_line) +
        (static_cast<float>(speech_min_lines - 1) * wrap_gap);

    const float fixed_body = engine::ui::row_height + caption_gap + line +
                             field_gap + voice_gap + engine::ui::row_height;

    float wanted = dialog_content_top + dialog_body_gap + fixed_body +
                   default_speech + message_gap + line + message_gap +
                   engine::ui::theme::modal_footer_height + dialog_padding +
                   engine::ui::theme::stroke;

    if (wanted > ceiling) {
        const float shrink =
            std::min(wanted - ceiling, default_speech - min_speech);

        wanted -= shrink;
    }

    return {
        .line = line,
        .height = std::min(wanted, ceiling),
        .detail_min = fixed_body,
    };
}

/// The two columns of the modal body: the name list on the left and the detail
/// pane of the selected preset on the right.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param entry Single element of the caller's collection, read only.
/// @param view View state read and updated for this frame.
/// @param content Inner content rectangle, excluding panel padding.
/// @param body_top Scalar value in body top, in the units of the surrounding
/// layout.
/// @param body_bottom Lower bound of the text area in logical pixels.
/// @param alpha Clamped alpha in 0 to 1.
/// @param ready True when the action is enabled and acknowledged.
/// @param detail_room True to enable detail room; false to leave it off.
/// @throws std::exception when a called operation fails or allocates.
void character_edit_presets_modal_local::draw_presets_body(
    core::game &game, frame &frame, data::character &entry,
    character_state &view, const rect &content, float body_top,
    float body_bottom, float alpha, bool ready, bool detail_room) {
    const float list_width = content.w * list_share;

    const rect list_area{
        .x = content.x,
        .y = body_top,
        .w = list_width,
        .h = std::max(0.0F, body_bottom - body_top),
    };

    const rect pane{
        .x = content.x + list_width + column_gap,
        .y = body_top,
        .w = std::max(0.0F, content.w - list_width - column_gap),
        .h = std::max(0.0F, body_bottom - body_top),
    };

    if (const std::optional<std::size_t> picked =
            game.editors_ui().draw_preset_names(frame, entry, view, list_area,
                                                body_bottom, ready, alpha)) {
        if (*picked != view.preset_index) {
            // Editors keep the caret and the scroll of the preset that
            // was open, not of the one the player just selected.
            character_edit_presets_modal_internal_helpers::reset_preset_editors(
                frame);
        }

        view.preset_index = *picked;
        game.character_editor().presets_message.at(0) = '\0';
    }

    character_edit_presets_modal_local::clamp_preset_index(entry, view);
    game.editors_ui().sync_preset_preview(entry, view, ready);

    if (!entry.presets.empty() && pane.w > 0.0F && detail_room) {
        game.editors_ui().draw_preset_detail(frame, entry, view, pane,
                                             body_bottom, ready, alpha);
    }
}

/// Where the footer sits and where its optional message line sits above
/// it.
struct footer_place {
    float top = 0.0F;
    float message_top = 0.0F;
    float line = 0.0F;
};

void character_edit_presets_modal_local::draw_presets_footer(
    core::game &game, frame &frame, std::string_view message,
    const rect &content, const footer_place &place, float alpha, bool ready) {
    if (!message.empty()) {
        screen_helpers::label(frame,
                              {
                                  .x = content.x,
                                  .y = place.message_top,
                                  .w = content.w,
                                  .h = place.line,
                              },
                              message, engine::ui::theme::body_size,
                              engine::ui::theme::error.scaled_alpha(alpha));
    }

    const dialog_action action = form_helpers::dialog_footer(
        frame,
        {
            .x = content.x,
            .y = place.top,
            .w = content.w,
            .h = engine::ui::theme::modal_footer_height,
        },
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonConfirm),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = true, .confirm_enabled = true, .opacity = alpha},
        widget_key("presets-dialog-confirm"),
        widget_key("presets-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (action == dialog_action::Confirm) {
        game.editors_ui().confirm_presets_modal();
    } else if (form_helpers::dialog_cancelled(
                   frame, action == dialog_action::Cancel)) {
        game.editors_ui().close_presets_modal();
    }
}
} // namespace

void ui::editor_host::draw_presets_modal(frame &frame, float opacity,
                                         bool interactive) const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();
    voice_preview *preview = game.preset_voice_preview();

    if (preview != nullptr) {
        preview->update(frame.metrics().dt());

        if (preview->failed()) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::errVoiceUnreadable);
        }
    }

    if (entry == nullptr || game.character_view() == nullptr) {
        if (preview != nullptr) {
            preview->stop();
        }

        return;
    }

    character_state &view = *game.character_view();
    const float alpha = engine::ui::modal_alpha(opacity);

    character_edit_presets_modal_local::clamp_preset_index(*entry, view);

    const presets_modal_metrics metrics =
        character_edit_presets_modal_local::measure_presets_modal(
            frame, static_cast<float>(frame.metrics().dp_height()) -
                       (page_padding_y * 2.0F));

    const dialog_window shell(frame,
                              {
                                  .width = presets_panel_width,
                                  .height = metrics.height,
                                  .margin = page_padding_y,
                              },
                              engine::i18n::tr(engine::i18n::key::presetsTitle),
                              opacity, interactive && alpha >= 1.0F);

    const rect content = shell.content();
    const bool ready = shell.ready();

    const float footer_top =
        content.y + content.h - engine::ui::theme::modal_footer_height;

    const float message_top =
        std::max(content.y, footer_top - message_gap - metrics.line);

    const float body_bottom = message_top - message_gap;

    const float body_top = content.y + dialog_body_gap;

    character_edit_presets_modal_local::draw_presets_body(
        game, frame, *entry, view, content, body_top, body_bottom, alpha, ready,
        body_bottom - body_top >= metrics.detail_min);

    const std::string_view message{editor.presets_message.data()};

    character_edit_presets_modal_local::draw_presets_footer(
        game, frame, message, content,
        {.top = footer_top, .message_top = message_top, .line = metrics.line},
        alpha, ready);
}
} // namespace manotete::game::ui
