#ifndef MANOTETE_ENGINE_UI_FONT_BLOB_READER_H
#define MANOTETE_ENGINE_UI_FONT_BLOB_READER_H

#include <memory>
#include <string>

#include "manotete/engine/ui/font_set.h"

namespace manotete::engine::ui::detail {
/// Reads one font file into the shared blob every rasterizer opens its faces
/// on, so two roles that name the same file read those bytes once.
class font_blob_reader {
  public:
    /// @param path Font file to read.
    /// @param required Whether losing the file leaves the interface with no
    /// text at all, which is reported as an error instead of a degradation.
    /// @return The font bytes, or null when the file is missing, empty or
    /// unreadable.
    /// @throws std::bad_alloc when a container or string grows.
    static std::shared_ptr<const font_blob> read(const std::string &path,
                                                 bool required);
};
} // namespace manotete::engine::ui::detail

#endif // MANOTETE_ENGINE_UI_FONT_BLOB_READER_H
