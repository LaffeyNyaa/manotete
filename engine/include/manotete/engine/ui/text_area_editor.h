#ifndef MANOTETE_ENGINE_UI_TEXT_AREA_EDITOR_H
#define MANOTETE_ENGINE_UI_TEXT_AREA_EDITOR_H

#include <cstddef>
#include <memory>
#include <string_view>

#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/text_field_widget.h"

namespace manotete::engine::ui {
/// The multi-line editor's session, undo history, key handling and painting.
class text_area_editor {
  public:
    explicit text_area_editor(frame &target, surface_painter *painter = nullptr,
                              text_field_widget *fields = nullptr);

    ~text_area_editor();
    text_area_editor(const text_area_editor &) = delete;
    text_area_editor &operator=(const text_area_editor &) = delete;
    text_area_editor(text_area_editor &&) = delete;
    text_area_editor &operator=(text_area_editor &&) = delete;

    void bind(text_area_session &session);
    text_input_result run();

    /// The layout of this frame's text at the area's width, read through the
    /// text engine's cache so the painter and the hit test see identical rows.
    /// @throws std::bad_alloc when a container grows.
    [[nodiscard]] std::shared_ptr<const text_detail::text_layout>
    layout() const;

    /// Snapshots at most one undo step per frame however many edits the frame
    /// lands, and drops the history of a buffer the screen swapped underneath
    /// it, because replaying this field's edits into another field's text would
    /// corrupt both.
    void record();

    /// Applies an insertion on a copy, so a refused edit records no undo step
    /// and leaves the buffer and the selection bit for bit untouched.
    /// @throws std::bad_alloc when a container grows.
    bool insert(std::string_view incoming);

    /// @return True when Cutting, Backspace, or Delete replaced the selection.
    bool erase_selection();

    /// Undo and redo are mirrors of each other: one stack feeds the other and
    /// the restored snapshot carries the selection that belonged to it.
    /// @throws std::bad_alloc when a container or string grows.
    void replay(bool forward);

    /// Validates the history against the buffer only on the frame undo or redo
    /// is used, so an idle frame never scans and copies a large text.
    bool history_synced();

    void move_to(std::size_t offset, bool extend);

    void handle_keys() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_AREA_EDITOR_H
