#ifndef MANOTETE_GAME_UI_ABOUT_PAGE_H
#define MANOTETE_GAME_UI_ABOUT_PAGE_H

#include <string_view>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::ui {
struct about_state;

/// The About page's license list and document pane: the rows this build
/// carries, the document they select and the fade between two documents.
class about_page {
  public:
    /// The name and license identifier of the open document, both elided at
    /// their own ends when the pane is narrow; a document that is not a license
    /// carries no identifier.
    struct document_header_text {
        std::string_view name;
        std::string_view spdx;
    };

    /// Draws the license rows and the version readout below them.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state About page state whose selection and scroll are updated.
    /// @param area Box the list occupies in logical pixels.
    /// @param version Version string shown under the list.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_license_list(engine::ui::frame &frame, about_state &state,
                                  const engine::ui::rect &area,
                                  std::string_view version);

    /// Draws the selected document and routes the fade between two documents.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state About page state whose document and fade are updated.
    /// @param area Box the pane occupies in logical pixels.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_document(engine::ui::frame &frame, about_state &state,
                              const engine::ui::rect &area);

  private:
    /// The document height measured at `width`; the pane remeasures only when
    /// the width it last cached is no longer the one it must draw at.
    static float measured_document(engine::ui::frame &frame, about_state &state,
                                   std::string_view text,
                                   const engine::ui::text_style &style,
                                   float width);

    /// Draws one license row and reports whether it was pressed.
    static bool draw_row(engine::ui::frame &frame, engine::ui::widget_id id,
                         const engine::ui::rect &box, std::string_view label,
                         bool selected);

    /// Returns the document scroll to the top, which is what actually moves
    /// the text, since the offset lives in the widget state.
    static void reset_text_scroll(engine::ui::frame &frame, about_state &state);

    /// Draws the version label and the version itself.
    static void draw_version(engine::ui::frame &frame,
                             const engine::ui::rect &box,
                             std::string_view version);

    /// Routes the fade between documents, swapping the document only while the
    /// pane is invisible.
    static void update_document(about_state &state);

    /// Reflows the selected document into the pane's prose.
    static void build_document(about_state &state);

    /// Names the document and its license above the prose.
    static void draw_document_header(engine::ui::frame &frame,
                                     const engine::ui::rect &box,
                                     const document_header_text &text,
                                     float alpha);

    /// Draws the reflowed prose and owns its scroll offset.
    static void draw_document_body(engine::ui::frame &frame,
                                   const engine::ui::rect &box,
                                   about_state &state, float alpha);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ABOUT_PAGE_H
