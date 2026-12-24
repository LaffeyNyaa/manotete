#ifndef MANOTETE_ENGINE_UI_TEXT_AREA_WIDGET_H
#define MANOTETE_ENGINE_UI_TEXT_AREA_WIDGET_H

#include <cstddef>
#include <memory>

#include "manotete/engine/ui/widget_base.h"

namespace manotete::engine::ui {
class text_area_editor;

/// Multi-line text editor that wraps text into a box and edits it in place.
class text_area_widget : public widget_base {
  public:
    text_area_widget(frame &target, surface_painter &painter);
    ~text_area_widget() override;

    text_area_widget(const text_area_widget &) = delete;
    text_area_widget &operator=(const text_area_widget &) = delete;
    text_area_widget(text_area_widget &&) = delete;
    text_area_widget &operator=(text_area_widget &&) = delete;

    /// Draws a multi-line text field that wraps the text into `box` and edits
    /// it in place. Enter starts a new line, and Ctrl+Z/Y undo and redo, and a
    /// double click selects the word under the pointer. While focused and its
    /// text overflows, the area keeps the wheel and the one-finger pan over its
    /// box for itself and an enclosing scroll region defers both to it.
    /// @throws std::bad_alloc when a container grows.
    text_input_result text_area(widget_id id, const rect &box,
                                std::string &text, std::size_t max_length = 0,
                                bool enabled = true, float opacity = 1.0F);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_AREA_WIDGET_H
