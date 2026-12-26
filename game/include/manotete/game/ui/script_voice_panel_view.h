#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_PANEL_VIEW_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_PANEL_VIEW_H

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/script_voice_panel_internal_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::data {
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui::detail {
/// The script editor's voice column: the two online switches, the language
/// readout, the tone dropdown, the generation buttons, and the bands the scroll
/// region measures the column with.
class script_voice_panel_view {
  public:
    /// The bands the panel stacks this frame, in draw order.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Measured bands in logical pixels.
    static script_edit::voice_bands bands(const core::game &game);

    /// The whole column's scroll height: the padding, the bands and the status
    /// line the last band ends at.
    /// @param bands Read-only bands measured for this frame.
    /// @return Computed height in logical pixels.
    static float content_height(const script_edit::voice_bands &bands);

    /// The language the selected line's speaker synthesizes in, resolved
    /// through the same speaker rule the generate buttons use.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param line Line whose speaker is read, or nullptr when none is
    /// selected.
    /// @return Borrowed UTF-8 text valid while the underlying state lives.
    static std::string_view speaker_language(const core::game &game,
                                             const data::script_line *line);

    /// Draws both online rows, which share one config button width.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param alpha Clamped fade opacity in 0 to 1.
    /// @param state Script state holding the online and tone fields.
    /// @param content Content rectangle the column lays out in.
    /// @param top Top edge of the first row.
    static void draw_online_rows(engine::ui::frame &frame, core::game &game,
                                 float alpha, script_state &state,
                                 const engine::ui::rect &content, float top);

    /// Draws the tone row, its label and its dropdown.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view Scroll view the dropdown clips against.
    /// @param state Script state holding the tone dropdown.
    /// @param line Line whose tone is read, or nullptr when none is selected.
    /// @param content Content rectangle the column lays out in.
    /// @param top Top edge of the row.
    /// @param alpha Clamped fade opacity in 0 to 1.
    static void draw_tone_row(core::game &game, engine::ui::frame &frame,
                              const engine::ui::rect &view, script_state &state,
                              data::script_line *line,
                              const engine::ui::rect &content, float top,
                              float alpha);

    /// Draws the four generation buttons and the voice actions under them.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Script state holding the running batch.
    /// @param line Line the buttons act on, or nullptr when none is selected.
    /// @param content Content rectangle the column lays out in.
    /// @param top Top edge of the first button.
    /// @param alpha Clamped fade opacity in 0 to 1.
    static void draw_voice_buttons(core::game &game, engine::ui::frame &frame,
                                   script_state &state, data::script_line *line,
                                   const engine::ui::rect &content, float top,
                                   float alpha);

  private:
    /// The size one online row's name and caption fit at inside `inputs`.
    /// @param frame Current UI frame whose text measures the labels.
    /// @param inputs Labels and width the row measures against.
    /// @return The fitted sizes and widths.
    static script_edit::online_row_fit
    fit_online_row(engine::ui::frame &frame,
                   const script_edit::online_row_inputs &inputs);

    /// The size one config button's label fits at inside `width`.
    /// @param frame Current UI frame whose text measures the label.
    /// @param label Display label drawn for the control.
    /// @param width Width the button has to stay inside.
    /// @return The fitted size and width.
    static script_edit::button_fit fit_config_button(engine::ui::frame &frame,
                                                     std::string_view label,
                                                     float width);

    /// Draws one online row: its checkbox, its caption, its name and the config
    /// button both rows share.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param alpha Clamped fade opacity in 0 to 1.
    /// @param online Online state the row's switch is read and toggled through.
    /// @param content Content rectangle the column lays out in.
    /// @param top Top edge of the row.
    /// @param dialog Which of the two online stages the row configures.
    /// @param label Display label drawn for the row.
    /// @param ids The widget ids of the row's checkbox and config button.
    /// @param config The measured config button both rows share.
    /// @param config_label Display label drawn for the config button.
    static void draw_online_row(engine::ui::frame &frame, core::game &game,
                                float alpha, online_api_state &online,
                                const engine::ui::rect &content, float top,
                                online_config_dialog dialog,
                                std::string_view label,
                                const script_edit::online_row_ids &ids,
                                const script_edit::button_fit &config,
                                std::string_view config_label);

    /// The tone labels, shared with the dropdown popup and rebuilt only when
    /// the language changes.
    /// @param view View state read and updated for this frame.
    /// @return The cached option list.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::shared_ptr<const std::vector<std::string>>
    cached_tone_options(script_state &view);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_PANEL_VIEW_H
