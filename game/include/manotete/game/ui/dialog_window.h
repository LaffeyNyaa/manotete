#ifndef MANOTETE_GAME_UI_DIALOG_WINDOW_H
#define MANOTETE_GAME_UI_DIALOG_WINDOW_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/modal_metrics.h"

namespace manotete::game::ui {
using engine::ui::frame_state;
using engine::ui::rect;

/** Size and edge clamp a centered modal panel asks for; its own type so a width
    and a margin can never trade places at a call site. */
struct dialog_shape {
    float width = 0.0F;
    float height = 0.0F;
    float margin = modal_margin;
};

/** The centered modal frame every dialog repeats: it dims the backdrop at the
    fade's alpha, opens the shared modal input scope under the caller's ready
    gate, clamps the panel inside the safe viewport and draws the titled dialog
    panel. It owns that input scope for its lifetime, so the body and footer a
    site draws while it lives stay cut off from the page underneath exactly as
   the inline `modal_scope` plus `panel_box` plus `dialog_panel` triple did. */
class dialog_window {
  public:
    /** `opacity` is the dialog's live fade value; `ready` is the caller's own
        gate for whether the dialog may take input this frame, which the shell
        does not second-guess so each screen keeps its existing rule. */
    dialog_window(frame_state &frame, const dialog_shape &shape,
                  std::string_view title, float opacity, bool ready);

    dialog_window(const dialog_window &) = delete;
    dialog_window &operator=(const dialog_window &) = delete;
    dialog_window(dialog_window &&) = delete;
    dialog_window &operator=(dialog_window &&) = delete;
    ~dialog_window() = default;

    /** The clamped alpha the panel and every widget inside it paint with. */
    [[nodiscard]] float alpha() const { return alpha_; }

    /** Whether the dialog is fully revealed and clear to react this frame. */
    [[nodiscard]] bool ready() const { return ready_; }

    /** The area inside the panel below its title where the body lays out. */
    [[nodiscard]] const rect &content() const { return content_; }

    /** The footer band pinned to the panel's bottom edge, shared by every
        dialog that keeps `dialog_footer` glued to that edge. */
    [[nodiscard]] rect footer_box() const;

  private:
    float alpha_ = 0.0F;
    bool ready_ = false;
    engine::ui::modal_scope scope_;
    rect content_{};
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DIALOG_WINDOW_H
