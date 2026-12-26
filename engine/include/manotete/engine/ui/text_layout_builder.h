#ifndef MANOTETE_ENGINE_UI_TEXT_LAYOUT_BUILDER_H
#define MANOTETE_ENGINE_UI_TEXT_LAYOUT_BUILDER_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "manotete/engine/ui/text_layout.h"

namespace manotete::engine::ui::text_detail {
class text_engine_state;

/// Turns one text run into the rows a layout paints: a scanner walks the run
/// unit by unit, a placer decides where each row ends and a finisher closes the
/// last row, so the break rules and the caret mapping read the same row text.
class text_layout_builder {
  private:
    struct line_unit;
    struct line_builder;

  public:
    /// What the placer may do to one scanned unit: a space offers a break after
    /// itself, a wide glyph offers a break before itself, and a break unit owes
    /// a row of its own regardless of width.
    enum class unit_kind : std::uint8_t { Narrow, Space, Wide, LineBreak };

    /// Identifies one cached layout: the hash covers the run text and every
    /// style field or box width that changes a row, so two runs share an entry
    /// only when their rows would come out the same.
    static std::uint64_t layout_key(std::string_view text,
                                    std::span<const std::int32_t> fields);

    /// Drops one layout so the cache can take a new one. Any victim serves: one
    /// key names one set of row fields, so an early eviction costs a rebuild
    /// and never a different frame, and only the hit rate reads how old the
    /// victim was.
    static void evict_layout(text_engine_state &state);

    /// Classifies a code point for the placer. A space wins over its wide flag
    /// so an ideographic space still offers a break after itself rather than
    /// before, which is where a reader expects a row to end.
    static unit_kind unit_kind_of(std::uint32_t codepoint);

    /// Starts a run: clears the output and captures the canonical face once, so
    /// the scanner, the placer and the finisher all measure against the face
    /// the painter will use.
    static line_builder make_line_builder(text_engine_state &state,
                                          std::string_view text,
                                          const text_style &style, float width,
                                          bool wrap, bool ellipsis,
                                          text_layout &out);

    /// Appends one row ending at `end` and folds its measured width into the
    /// run width, which is what every caller of the layout reads as the widest
    /// row.
    /// @throws std::bad_alloc when a container or string grows.
    static void builder_emit_line(line_builder &builder, std::size_t end,
                                  float emitted);

    /// Ends the row at a hard line break: the break byte itself is consumed but
    /// never measured, so the next row starts on the following byte.
    static void builder_break_line(line_builder &builder);

    /// Ends the row at the last offered break and rewinds to it. Rows are cut
    /// at the last break so the earlier row keeps the width it had when the
    /// break was offered; wrapping at the overflow point itself would split a
    /// word wherever it happened to cross the limit.
    static void builder_soft_break(line_builder &builder);

    /// Places one unit: a break unit ends the row, an overflowing unit first
    /// cuts the row at the offered break, and anything else joins the row in
    /// progress. Testing the overflow before adding the advance is what keeps a
    /// unit that exactly fills the limit on the current row.
    static void builder_push_unit(line_builder &builder, const line_unit &unit);

    /// Scans the next unit at the cursor. A run with no wrap or no width still
    /// walks the whole text, because the rows the placer records are the same
    /// rows the caret maps back through.
    static bool builder_next_unit(line_builder &builder, line_unit &unit);

    /// Resolves the row pitch once per run: an explicit style height wins, and
    /// a zero falls back to the face's natural height, which is the value the
    /// caller's stack of rows must use to match the glyphs it paints.
    static float builder_line_height(const line_builder &builder);

    /// Closes the run: the trailing row has no terminator, so it is emitted
    /// here, and the omitted-row-indicator rule and the stacked row heights
    /// follow only once the row count is final.
    static void builder_finish(line_builder &builder);

    /// Builds the rows of one run in a single pass and closes them, which is
    /// what the cache miss path calls.
    static void build_lines(text_engine_state &state, std::string_view text,
                            const text_style &style, float width, bool wrap,
                            bool ellipsis, text_layout &out);
};
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_TEXT_LAYOUT_BUILDER_H
