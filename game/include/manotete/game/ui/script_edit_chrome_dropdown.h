#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_DROPDOWN_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_DROPDOWN_H

#include <cstddef>
#include <functional>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/script_edit_chrome.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;
using script_edit::dropdown_insets;

/// The chrome's own dropdown skin, wrapped around the shared animated panel so
/// the option rows stay one implementation.
struct script_edit_chrome_dropdown {
    /// How many options a chrome dropdown holds and which one it shows;
    /// bundled so the count and the selected index cannot trade places at a
    /// call site.
    struct dropdown_selection {
        std::size_t count;
        int selected;
    };

    /// Draws the trigger and its option panel, reporting the panel area while
    /// it is visible or still fading out.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param shown Label the trigger displays.
    /// @param count Number of entries or repetitions requested; zero produces
    /// none.
    ///
    /// @param empty Whether the option list holds no entry.
    /// @param open Whether the panel is expanded.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param enabled True when the control accepts input.
    /// @param centered True to center the label and use the centered insets.
    /// @param insets Text and arrow insets the skin keeps.
    /// @param panel_area Receives the animated panel box, or nullptr.
    /// @param animate Draws the shared animated panel and returns its choice.
    /// @param on_pick Applies the picked index.
    template <typename animate_fn>
    static void chrome_dropdown_body(frame &frame, widget_id id,
                                     const rect &box, std::string_view shown,
                                     std::size_t count, bool empty, bool &open,
                                     float alpha, bool enabled, bool centered,
                                     const dropdown_insets &insets,
                                     rect *panel_area, animate_fn &&animate,
                                     const std::function<void(int)> &on_pick);

    /// Resolves the shown label and runs the shared trigger skin and option
    /// panel over either an owned or a borrowed option list.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param options Labels the panel offers.
    /// @param shown Label the trigger displays.
    /// @param selection How many options exist and which one is current.
    /// @param open Whether the panel is expanded.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param on_pick Applies the picked index.
    /// @param enabled True when the control accepts input.
    /// @param centered True to center the label and use the centered insets.
    /// @param insets Text and arrow insets the skin keeps.
    /// @param panel_area Receives the animated panel box, or nullptr.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    template <typename options_type>
    static void
    chrome_dropdown_impl(frame &frame, widget_id id, const rect &box,
                         const options_type &options, std::string_view shown,
                         const dropdown_selection &selection, bool &open,
                         float alpha, const std::function<void(int)> &on_pick,
                         bool enabled, bool centered,
                         const dropdown_insets &insets, rect *panel_area);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_DROPDOWN_H
