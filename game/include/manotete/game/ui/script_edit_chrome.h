#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_H

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui::script_edit {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

/// The chrome subset of `button_style`: which accent the button wears, whether
/// it is destructive, whether it takes input, and its font size. Bundled
/// because the flags sit side by side, so a swap draws an ordinary row as a
/// delete action or leaves a disabled one clickable, and because the size
/// follows the flags, an `int` written one position early would compile as
/// `true`.
struct chrome_look {
    bool primary = false;
    bool danger = false;
    bool enabled = true;
    int size = engine::ui::theme::body_size;
};

/// The insets a dropdown keeps for its label text and arrow; bundled because
/// three adjacent floats swap silently at a call site.
struct dropdown_insets {
    float pad_left = 10.0F;
    float pad_right = 26.0F;
    float arrow_right = 8.0F;
};

/// The insets a dropdown takes when its label needs no custom clearance.
inline constexpr dropdown_insets default_dropdown_insets{};

/// The scroll region a dropdown lives in and the control that region clips.
/// Bundled because two adjacent rects trade places silently at a call site, and
/// neither one means anything before it is compared with the other.
struct dropdown_clip {
    rect view{};
    rect value_box{};
};

struct script_edit_chrome_helpers {
    /// Closes a dropdown whose control a scroll region has clipped away. A
    /// clipped control already stops taking presses, but the option panel of a
    /// dropdown opened while the row was visible keeps painting from the popup
    /// layer, outside that clip, so it would go on floating above whatever the
    /// scroll moved into the row's place; closing it lets the panel fade out
    /// the way any other dropdown does.
    static void close_scrolled_dropdown(const dropdown_clip &clip, bool &open);

    static bool chrome_button(frame &frame, widget_id id, const rect &box,
                              std::string_view label, float alpha,
                              chrome_look look = {});

    /// Draws one themed dropdown that fades with the chrome; the picked index
    /// is applied by `on_pick` while the queued option panel draws.
    /// `panel_area` receives the animated panel box so the caller can keep
    /// controls behind it from reacting.
    static void
    chrome_dropdown(frame &frame, widget_id id, const rect &box,
                    const std::vector<std::string> &options, int selected,
                    bool &open, float alpha,
                    const std::function<void(int)> &on_pick,
                    bool enabled = true, bool centered = true,
                    const dropdown_insets &insets = default_dropdown_insets,
                    rect *panel_area = nullptr);

    /// The same dropdown from labels the caller keeps across frames, so a panel
    /// that stays open does not copy its whole option list every frame.
    static void chrome_dropdown(
        frame &frame, widget_id id, const rect &box,
        const std::shared_ptr<const std::vector<std::string>> &options,
        int selected, bool &open, float alpha,
        const std::function<void(int)> &on_pick, bool enabled = true,
        bool centered = true,
        const dropdown_insets &insets = default_dropdown_insets,
        rect *panel_area = nullptr);

    static float chrome_section_title(frame &frame, const rect &box,
                                      std::string_view title, float alpha);
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_H
