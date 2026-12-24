#ifndef MANOTETE_ENGINE_UI_SCROLL_WIDGET_H
#define MANOTETE_ENGINE_UI_SCROLL_WIDGET_H

#include <memory>

#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Scrolling regions, their scrollbars and the wheel and pan input that drives
/// both scroll regions and dropdown panels.
class scroll_widget : public widget_base {
  public:
    scroll_widget(frame &target, surface_painter &painter);
    ~scroll_widget() override;

    scroll_widget(const scroll_widget &) = delete;
    scroll_widget &operator=(const scroll_widget &) = delete;
    scroll_widget(scroll_widget &&) = delete;
    scroll_widget &operator=(scroll_widget &&) = delete;

    /// Clips the contents of a scrolling region and scrolls it with the wheel.
    float scroll_area(widget_id id, const rect &box, float content_height);

    /// Ends a scrolling region and draws its scroll bar; `opacity` fades the
    /// bar with the panel around it.
    void scroll_area_end(widget_id id, const rect &box, const scroll_view &view,
                         float opacity = 1.0F);

    /// Returns a scroll region to its top: clears both the wheel target and the
    /// eased offset, which is also safe while its thumb is grabbed.
    void scroll_reset(widget_id id);

    /// Clears a text widget's editing state so a freshly bound value never
    /// inherits the previous one's caret, selection or scroll position.
    void text_reset(widget_id id);

    /// @param item Item rect as drawn this frame, with the scroll offset
    /// already applied.
    void scroll_reveal(widget_id id, const rect &view, float content_height,
                       const rect &item);

    /// Advances one scrollable surface and returns the offset it paints.
    float update_scroll(widget_id id, const rect &area,
                        const widget_detail::scroll_metrics &metrics,
                        scroll_scope scope);

    /// Eases the thumb's hover and drag tints and paints the surface's bar.
    void draw_scrollbar(widget_state &state,
                        const widget_detail::scroll_metrics &metrics,
                        const widget_detail::scrollbar_view &view,
                        bool enabled = true);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SCROLL_WIDGET_H
