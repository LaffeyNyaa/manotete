#include "manotete/engine/ui/font_set.h"

#include <string>

#include "manotete/engine/ui/font.h"
#include "manotete/engine/ui/font_blob_reader.h"

namespace manotete::engine::ui {
font_set load_font_set() {
    const std::string body_path = find_body_path();
    const std::string title_path = find_title_path();
    const std::string fallback_path = find_fallback_path();

    font_set fonts;
    fonts.body = detail::font_blob_reader::read(body_path, true);

    // Two roles that name one file share one blob, so the file is read once and
    // every rasterizer opens its faces on the same bytes.
    fonts.title = title_path.empty() || title_path == body_path
                      ? fonts.body
                      : detail::font_blob_reader::read(title_path, false);

    if (fallback_path.empty() || fallback_path == body_path) {
        fonts.fallback = fonts.body;
    } else if (fallback_path == title_path) {
        fonts.fallback = fonts.title;
    } else {
        fonts.fallback = detail::font_blob_reader::read(fallback_path, false);
    }

    return fonts;
}
} // namespace manotete::engine::ui
