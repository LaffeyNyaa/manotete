#ifndef MANOTETE_ENGINE_UI_TEXT_FIELD_WIDGET_H
#define MANOTETE_ENGINE_UI_TEXT_FIELD_WIDGET_H

#include <cstddef>
#include <memory>
#include <string_view>

#include "manotete/engine/ui/widget_base.h"

namespace manotete::engine::ui {
/// Single-line text editing, caret blink and the shared text-field frame.
class text_field_widget : public widget_base {
  public:
    text_field_widget(frame &target, surface_painter &painter);
    ~text_field_widget() override;

    text_field_widget(const text_field_widget &) = delete;
    text_field_widget &operator=(const text_field_widget &) = delete;
    text_field_widget(text_field_widget &&) = delete;
    text_field_widget &operator=(text_field_widget &&) = delete;

    /// Draws a single-line text field and edits the text in place; with
    /// `password` set it paints bullets instead of the glyphs it holds,
    /// `opacity` fades the field with the panel around it, and `charset`
    /// filters the characters typed or pasted into it.
    /// @throws std::bad_alloc when a container grows.
    text_input_result text_input(widget_id id, const rect &box,
                                 std::string &text, std::size_t max_length = 0,
                                 bool password = false, float opacity = 1.0F,
                                 text_charset charset = text_charset::Any);

    /// Paints a text field's frame: the focus animation, the filled box and the
    /// stroke; `enabled` selects the disabled border and `alpha` fades the
    /// field with the panel around it.
    void text_field_frame(const rect &box, widget_state &state, bool focused,
                          bool enabled, float alpha);

    /// Publishes the focused field's box and caret, so the interface lifts the
    /// caret clear of the on-screen keyboard.
    void publish_text_focus(widget_id id, const rect &box,
                            const rect &caret_box);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_FIELD_WIDGET_H
