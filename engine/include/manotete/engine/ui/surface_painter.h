#ifndef MANOTETE_ENGINE_UI_SURFACE_PAINTER_H
#define MANOTETE_ENGINE_UI_SURFACE_PAINTER_H

#include <memory>
#include <string_view>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// The drawing primitives shared by every widget and screen: panels, rules,
/// labels, progress bars, scrollbars, carets and the modal backdrop.
class surface_painter {
  public:
    surface_painter(draw_list *target, text_engine *engine,
                    const frame_metrics &metrics);

    ~surface_painter();
    surface_painter(const surface_painter &) = delete;
    surface_painter &operator=(const surface_painter &) = delete;
    surface_painter(surface_painter &&) = delete;
    surface_painter &operator=(surface_painter &&) = delete;

    /// Paints a rounded panel: a flat fill framed by a 1dp border, both faded
    /// by `opacity`. The engine had no ordinary panel primitive, so every
    /// screen re-derived the same fill_rounded + stroke pair by hand.
    void panel_surface(const rect &box, const panel_look &look,
                       float opacity = 1.0F);

    /// Draws a 1dp horizontal rule starting at `at` and running `length` wide.
    /// @param at Start point in dp.
    /// @param length Rule length in dp.
    void divider_h(const point &at, float length, const color &line,
                   float opacity = 1.0F);

    void draw_text(const rect &box, std::string_view text,
                   const text_style &style);

    void label_centered(const rect &box, std::string_view text, int size,
                        const color &tint);

    void progress_bar(const rect &box, float fraction);

    /// @param opacity Fades the backdrop with its dialog.
    void modal_backdrop(float opacity = 1.0F);

    /// Paints a surface's scrollbar through the one shared path so a dropdown,
    /// a scroll region and the text area's own bar never drift apart.
    void draw_scrollbar(widget_state &state,
                        const widget_detail::scroll_metrics &metrics,
                        const widget_detail::scrollbar_view &view, bool hot,
                        bool dragging);

    void paint_scrollbar(const widget_detail::scroll_metrics &metrics,
                         const widget_detail::scrollbar_view &view, float hover,
                         float drag);

    /// @param blink Blink phase; a fully faded caret draws nothing.
    void draw_caret(const rect &caret_box, float blink, float alpha);

    [[nodiscard]] draw_list &draw();
    [[nodiscard]] text_engine &text();
    [[nodiscard]] const text_engine &text() const;
    [[nodiscard]] rect viewport() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SURFACE_PAINTER_H
