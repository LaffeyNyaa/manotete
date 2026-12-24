#ifndef MANOTETE_ENGINE_UI_TEXT_EDIT_BUFFER_H
#define MANOTETE_ENGINE_UI_TEXT_EDIT_BUFFER_H

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
class frame;

/// Shared editing rules for the single-line field and the multi-line area:
/// caret clamping, selection, deletion, insertion and clipboard access.
class text_edit_buffer {
  public:
    explicit text_edit_buffer(frame &owner);
    ~text_edit_buffer();
    text_edit_buffer(const text_edit_buffer &) = delete;
    text_edit_buffer &operator=(const text_edit_buffer &) = delete;
    text_edit_buffer(text_edit_buffer &&) = delete;
    text_edit_buffer &operator=(text_edit_buffer &&) = delete;

    /// Keeps a field's caret and anchor inside the text it now holds; a screen
    /// may replace the text while the field is focused, and a later erase must
    /// not trust a stale offset.
    /// @throws std::bad_alloc when a container grows.
    static void clamp_text_offsets(std::string_view text, widget_state &state);

    /// Drops the selection of a field that lost the focus, so the highlight
    /// never outlives the editing session and paints over an idle field.
    static void drop_idle_selection(widget_state &state, bool focused);

    /// Replaces the selected range with `inserted` after dropping the
    /// characters `charset` rejects and moves the caret there, folding the
    /// anchor; the edit is refused when the result would exceed `max_length`
    /// (zero is unlimited).
    /// @throws std::bad_alloc when a container grows.
    static bool text_insert(std::string &text, std::size_t &caret,
                            std::size_t &anchor, std::string_view inserted,
                            std::size_t max_length, text_charset charset);

    /// Removes the selected bytes and folds both carets onto the cut point;
    /// reports whether there was a selection at all.
    /// @throws std::bad_alloc when a container grows.
    static bool erase_selected_text(std::string &text, std::size_t &caret,
                                    std::size_t &anchor);

    /// Removes the code point before the caret and folds both carets onto it.
    /// @throws std::bad_alloc when a container grows.
    static bool erase_previous_codepoint(std::string &text,
                                         widget_state &state);

    /// Removes the code point after the caret and leaves both carets where
    /// they are.
    /// @throws std::bad_alloc when a container grows.
    static bool erase_next_codepoint(std::string &text, std::size_t &caret);

    /// Puts the selected bytes on the clipboard and reports whether there was
    /// a selection to copy.
    /// @throws std::bad_alloc when a container grows.
    static bool copy_selection(std::string_view text, std::size_t caret,
                               std::size_t anchor);

    /// The clipboard's text, or nothing when the platform hands out none.
    /// @throws std::bad_alloc when a container grows.
    [[nodiscard]] static std::optional<std::string> clipboard_text();

    static void select_all(std::string_view text, widget_state &state);

    /// Deletes the selection, or the code point before the caret.
    /// @throws std::bad_alloc when a container grows.
    static bool erase_backward(std::string &text, widget_state &state);

    /// Deletes the selection, or the code point after the caret.
    /// @throws std::bad_alloc when a container grows.
    static bool erase_forward(std::string &text, widget_state &state);

    /// Advances the shared text caret fade and blink; input or a click restarts
    /// it fully visible, while an active selection holds it steady.
    float caret_opacity(widget_state &state, bool focused, bool selecting,
                        bool restart);

    /// Whether this frame's key events should restart the caret blink: a
    /// repeated key or a bare modifier press does not count as typing.
    [[nodiscard]] bool caret_restart() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_EDIT_BUFFER_H
