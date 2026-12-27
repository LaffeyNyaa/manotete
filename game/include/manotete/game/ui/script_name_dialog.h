#ifndef MANOTETE_GAME_UI_SCRIPT_NAME_DIALOG_H
#define MANOTETE_GAME_UI_SCRIPT_NAME_DIALOG_H

#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/state_script.h"

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::ui {
/// The script list's create and rename dialogs: the name field, the map picker,
/// the height both dialogs share and the confirmations that write the store.
class script_name_dialog {
  public:
    static constexpr float script_dialog_width = 460.0F;
    static constexpr float script_dialog_error_height = 22.0F;
    static constexpr float script_dialog_field_gap = 10.0F;
    static constexpr float script_dialog_footer_gap = 16.0F;

    /// What the name dialog's height depends on; bundled because both are
    /// plain bools a call could swap.
    struct name_dialog_options {
        bool has_error = false;
        bool has_map_row = false;
    };

    /// The localized message for a key; its `{}` takes `name` when present.
    /// @param key Localization key of the message.
    /// @param name Text put into the key's placeholder, when it has one.
    /// @return The message in the current language.
    /// @throws std::bad_alloc when formatting allocates.
    static std::string localized_message(std::string_view key,
                                         std::string_view name = {});

    /// The height the name dialog needs for `options`.
    /// @param options What the dialog shows beyond its name row.
    /// @return Height in logical pixels.
    static float height(const name_dialog_options &options);

    /// Draws the name field and the map picker of the create dialog.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Script state holding the dialog's fields.
    /// @param content Content rectangle the dialog's body occupies.
    /// @param alpha Clamped fade opacity in 0 to 1.
    /// @param ready True when the dialog accepts input this frame.
    /// @param name_result Output receiving the name field's result.
    /// @param error_top Output receiving the top of the error line.
    /// @throws std::bad_alloc when the map options are collected.
    static void draw_rows(core::game &game, engine::ui::frame &frame,
                          script_state &state, const engine::ui::rect &content,
                          float alpha, bool ready,
                          engine::ui::text_input_result &name_result,
                          float &error_top);

    /// Draws the error line under the name field when there is one.
    /// @param frame Current UI frame whose surface draws the text.
    /// @param error Text to show, or empty when the field is valid.
    /// @param left Left edge of the line.
    /// @param top Top edge of the line.
    /// @param width Width of the line.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_name_error(engine::ui::frame &frame,
                                std::string_view error, float left, float top,
                                float width, float opacity);

    /// Applies the create dialog's footer action and the keys it answers.
    /// @param frame Current UI frame whose input is consumed.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Script state updated by the action.
    /// @param action Footer action the dialog reported.
    /// @param ready True when the dialog accepts input this frame.
    /// @param submitted True when the name field was submitted.
    /// @param has_maps True when a map exists to bind the script to.
    /// @throws std::bad_alloc when creating the script allocates.
    static void apply_create_result(engine::ui::frame &frame, core::game &game,
                                    script_state &state, dialog_action action,
                                    bool ready, bool submitted, bool has_maps);

    /// Renames the script the dialog was opened for, or records why it cannot.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Script state holding the entered name.
    /// @throws std::bad_alloc when the rename allocates.
    static void confirm_rename(core::game &game, script_state &state);

  private:
    /// Creates the script under the entered name and selects it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Script state holding the entered name and map.
    /// @throws std::bad_alloc when creating the script allocates.
    static void confirm_create(core::game &game, script_state &state);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_NAME_DIALOG_H
