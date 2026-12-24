#ifndef MANOTETE_ENGINE_UI_TEXT_PREBAKER_H
#define MANOTETE_ENGINE_UI_TEXT_PREBAKER_H

#include <cstdint>
#include <memory>
#include <optional>

#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
struct font_set;

/// Rasterizes queued glyphs on background threads, so the frame loop only
/// packs finished images instead of waiting for FreeType.
class text_prebaker {
  public:
    /// `fonts` is shared with every worker, which each opens its own faces on
    /// the same bytes.
    /// @throws std::bad_alloc when a container or string grows.
    text_prebaker(int worker_count, std::shared_ptr<const font_set> fonts);

    ~text_prebaker();
    text_prebaker(const text_prebaker &) = delete;
    text_prebaker &operator=(const text_prebaker &) = delete;
    text_prebaker(text_prebaker &&) = delete;
    text_prebaker &operator=(text_prebaker &&) = delete;

    /// Queues one glyph; a glyph already queued or being baked is dropped, so
    /// asking twice never costs a second bake.
    /// @throws std::bad_alloc when a container or string grows.
    void request(font_face face, std::uint32_t codepoint);

    /// @return One finished glyph, or nullopt when none has finished.
    std::optional<baked_glyph> take();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_PREBAKER_H
