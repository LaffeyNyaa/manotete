#ifndef MANOTETE_GAME_UI_BOTS_CONVERSATION_H
#define MANOTETE_GAME_UI_BOTS_CONVERSATION_H

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui {
/// Draws one computer player's conversation: the replies as left bubbles, the
/// messages it heard as right ones, and the tool traffic and the room events it
/// observed between them as centered gray lines, with the "view more" button
/// that asks the room for the older page.
class bots_conversation {
  public:
    /// Text styles of the conversation pane, built once per frame so the layout
    /// pass and the draw pass always measure with the same faces.
    struct bot_row_styles {
        engine::ui::text_style reply;
        engine::ui::text_style heard;
        engine::ui::text_style notice;
        engine::ui::text_style name;
        engine::ui::text_style system;
    };

    /// Paints the pane, its history button and every row it laid out, and
    /// keeps the pane's scroll, selection and measured rows up to date.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param bot Bot the pane belongs to.
    /// @param view The bot's conversation view, updated in place.
    /// @param pane Sub-pane rectangle whose rows are drawn.
    /// @param ready True when the pane may react to a press.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param driver Room driver the history button asks for an older page.
    /// @throws std::bad_alloc when laying out or drawing allocates.
    static void draw(frame &frame, const net::bot_info &bot,
                     bot_window_view &view, const rect &pane, bool ready,
                     float opacity, play::room_driver *driver);

    /// The centered gray hint a conversation pane with no lines shows, so an
    /// empty pane reads as an empty conversation instead of a broken one.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param pane Sub-pane rectangle whose rows are drawn.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_empty(frame &frame, const rect &pane, float opacity);

  private:
    /// Lays out one conversation row: a reply becomes a left bubble, the
    /// messages the bot heard right ones with the situational prompts and
    /// notices among them in a centered small face, and the tool traffic and
    /// observed room events plain centered lines. The row height includes the
    /// gap below it.
    /// @param frame Current UI frame whose text measures the row.
    /// @param entry The line to lay out.
    /// @param bot_name Name the speaker label falls back to.
    /// @param styles Styles the row is measured with this frame.
    /// @param area_width Width the row may use.
    /// @return The laid-out row.
    /// @throws std::bad_alloc when copying the line into the row allocates.
    static bot_row_layout bot_layout_row(frame &frame,
                                         const bot_view_entry &entry,
                                         std::string_view bot_name,
                                         const bot_row_styles &styles,
                                         float area_width);

    /// Draws one laid-out row with its top at `area.y`; a row still appearing
    /// fades in and slides up on top of the pane's own opacity, while the
    /// system lines stay the raw display text they arrived as.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param row Row rectangle in logical pixels.
    /// @param styles Styles the row is drawn with this frame.
    /// @param area Screen rectangle in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static void bot_draw_row(frame &frame, const bot_row_layout &row,
                             const bot_row_styles &styles, const rect &area,
                             float opacity);

    /// The "view more" button above the rows, which asks the room for the page
    /// older than the oldest line still loaded.
    /// @param frame Current UI frame whose surface draws the widget.
    /// @param bot Bot whose history the button extends.
    /// @param view The bot's conversation view, updated in place.
    /// @param log_box Pane the button sits in.
    /// @param top Top edge the button starts on.
    /// @param ready True when the button may react to a press.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param driver Room driver that receives the request.
    /// @return The top edge the rows start on below the button.
    static float draw_history_more(frame &frame, const net::bot_info &bot,
                                   bot_window_view &view, const rect &log_box,
                                   float top, bool ready, float opacity,
                                   play::room_driver *driver);

    /// The key the measured rows were built for: everything that would move a
    /// line, so a frame that changed nothing reuses the layout.
    /// @param frame Current UI frame whose scale joins the key.
    /// @param bot Bot whose name joins the key.
    /// @param view The bot's conversation view.
    /// @param width Width the rows are measured at.
    /// @return The folded key.
    static std::uint64_t conversation_layout_key(const frame &frame,
                                                 const net::bot_info &bot,
                                                 const bot_window_view &view,
                                                 float width);

    /// Takes the wheel and the one-finger pan over the pane, and stops the
    /// follow when the reader scrolls away from the newest line.
    /// @param frame Current UI frame holding the input state.
    /// @param view The bot's conversation view, updated in place.
    /// @param lines_box Box the rows scroll inside.
    /// @param follow Whether the pane stays pinned to its newest line.
    static void handle_scroll_input(frame &frame, bot_window_view &view,
                                    const rect &lines_box, bool &follow);

    /// Re-measures the rows when the key, the shown count or the pane width
    /// changed, and keeps the previous layout otherwise.
    /// @param frame Current UI frame whose text measures the rows.
    /// @param bot Bot whose name the rows are measured with.
    /// @param view The bot's conversation view, updated in place.
    /// @param lines_box Box the rows scroll inside.
    /// @param shown Number of entries the pane shows.
    /// @param first Index of the first shown entry.
    /// @param styles Styles the rows are measured with this frame.
    /// @throws std::bad_alloc when the row list grows.
    static void relayout_rows(frame &frame, const net::bot_info &bot,
                              bot_window_view &view, const rect &lines_box,
                              std::size_t shown, std::size_t first,
                              const bot_row_styles &styles);

    /// Eases the pane's offset toward its clamped target and returns the
    /// content height it scrolled over.
    /// @param frame Current UI frame whose delta time drives the spring.
    /// @param view The bot's conversation view, updated in place.
    /// @param lines_box Box the rows scroll inside.
    /// @param follow Whether the pane stays pinned to its newest line.
    /// @return The content height the rows need in dp.
    static float advance_scroll(frame &frame, bot_window_view &view,
                                const rect &lines_box, bool follow);

    /// Paints every row that overlaps the pane, clipped to it.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view The bot's conversation view repainted in place.
    /// @param lines_box Box the rows scroll inside.
    /// @param styles Styles the rows are drawn with this frame.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static void draw_rows(frame &frame, bot_window_view &view,
                          const rect &lines_box, const bot_row_styles &styles,
                          float opacity);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_BOTS_CONVERSATION_H
