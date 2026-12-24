#ifndef MANOTETE_ENGINE_UI_TEXT_ENGINE_H
#define MANOTETE_ENGINE_UI_TEXT_ENGINE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// Which end of an overlong single line `text_engine::elide` keeps.
enum class elide_side : std::uint8_t { End, Start };

namespace text_detail {
struct text_layout;
} // namespace text_detail

/// Lays out and paints text from the system fonts: it bakes glyphs into a
/// distance-field atlas once, breaks lines for the CJK and Latin scripts the
/// game ships in, and caches the measured layouts.
class text_engine {
  public:
    /// @throws std::runtime_error when no usable system font is found.
    /// @throws std::bad_alloc when a container or string grows.
    explicit text_engine(gpu::renderer &target);

    ~text_engine();
    text_engine(text_engine &&engine) noexcept;
    text_engine &operator=(text_engine &&engine) noexcept;
    text_engine(const text_engine &) = delete;
    text_engine &operator=(const text_engine &) = delete;

    /// Sets how many pixels one dp covers; glyphs stay in the cache because
    /// their distance fields scale to any density.
    void set_scale(float pixels_per_dp);

    [[nodiscard]] float scale() const;

    /// Height of one line of the given style in dp.
    /// @return Line box height in dp.
    [[nodiscard]] float line_height(const text_style &style) const;

    /// @return Single-line text width in dp.
    [[nodiscard]] float measure(std::string_view text,
                                const text_style &style) const;

    /// @return Height in dp inside a box of the given width.
    [[nodiscard]] float measure_height(std::string_view text,
                                       const text_style &style,
                                       float width) const;

    /// The visual rows the text wraps into inside a box of the given width,
    /// with each row's source start, so a multi-line editor maps its caret and
    /// selection through the same rows it draws. The shared owner keeps the
    /// layout alive even after the cache evicts its entry.
    [[nodiscard]] std::shared_ptr<const text_detail::text_layout>
    layout(std::string_view text, const text_style &style, float width) const;

    /// @return Height the text occupied, in dp.
    float draw(draw_list &out, std::string_view text, const rect &box,
               const text_style &style);

    /// Writes the text shortened with an ellipsis so that it fits the width, or
    /// copies it unchanged when it already fits.
    /// @param side Which end of an overlong line to keep.
    /// @throws std::bad_alloc when a container or string grows.
    /// @out Elided text written to `out`.
    void elide(std::string_view text, const text_style &style, float width,
               std::string &out, elide_side side = elide_side::End);

    /// @return Distance in dp from the text left edge to a caret before
    /// `byte_offset`.
    float caret_offset(std::string_view text, const text_style &style,
                       std::size_t byte_offset);

    /// @return Byte offset of the nearest character on a single line, on a
    /// character boundary.
    std::size_t caret_index(std::string_view text, const text_style &style,
                            float offset);

    /// Drops every cached layout, for example after a language change.
    void clear();

    /// Bakes the given code points into the atlas right away, so the text drawn
    /// before the background prebake reaches them never waits for one.
    void prebake_now(std::span<const std::uint32_t> codepoints);

    /// Queues the given code points, plus the ASCII and symbols the interface
    /// formats, for background rasterization.
    void begin_prebake(std::span<const std::uint32_t> codepoints);

    /// @return Fraction of queued glyphs already packed, in [0, 1].
    [[nodiscard]] float prebake_progress() const;

    [[nodiscard]] bool prebake_pending() const;

    /// Whether the queue just started was served entirely from the disk cache
    /// of baked glyphs, so a caller that also has its shaders cached can skip
    /// the loading screen instead of presenting one already-complete frame.
    [[nodiscard]] bool prebake_cached() const;

    /// @param budget_microseconds Time budget for packing finished glyphs.
    void advance_prebake(std::uint64_t budget_microseconds);

    /// Runs once per frame before anything is laid out: it packs the glyphs
    /// that finished in the background, so text reaches the atlas without the
    /// frame that first prints it having to bake, and it reopens the atlas when
    /// it ran out of pages during the previous frame.
    void begin_frame();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_ENGINE_H
