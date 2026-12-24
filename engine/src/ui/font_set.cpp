#include "manotete/engine/ui/font_set.h"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/ui/font.h"

namespace manotete::engine::ui {
namespace {
/// `required` marks the body font: losing it leaves the interface with no text
/// at all, so that failure is an error rather than a degradation.
struct font_set_helpers {
    static void report_unreadable(const std::string &path, bool required) {
        if (required) {
            core::log_error(i18n::key::logFontUnreadable, path);
        } else {
            core::log_warning(i18n::key::logFontUnreadable, path);
        }
    }

    static std::shared_ptr<const font_blob> read_blob(const std::string &path,
                                                      bool required) {
        if (path.empty()) {
            return nullptr;
        }

        std::vector<std::uint8_t> bytes;

        try {
            bytes = platform::file::file_io::read(path);
        } catch (const std::runtime_error &) {
            font_set_helpers::report_unreadable(path, required);
            return nullptr;
        }

        if (bytes.empty()) {
            font_set_helpers::report_unreadable(path, required);
            return nullptr;
        }

        auto blob = std::make_shared<font_blob>();
        blob->bytes = std::move(bytes);
        return blob;
    }
};
} // namespace

font_set load_font_set() {
    const std::string body_path = find_body_path();
    const std::string title_path = find_title_path();
    const std::string fallback_path = find_fallback_path();

    font_set fonts;
    fonts.body = font_set_helpers::read_blob(body_path, true);

    // Two roles that name one file share one blob, so the file is read once and
    // every rasterizer opens its faces on the same bytes.
    fonts.title = title_path.empty() || title_path == body_path
                      ? fonts.body
                      : font_set_helpers::read_blob(title_path, false);

    if (fallback_path.empty() || fallback_path == body_path) {
        fonts.fallback = fonts.body;
    } else if (fallback_path == title_path) {
        fonts.fallback = fonts.title;
    } else {
        fonts.fallback = font_set_helpers::read_blob(fallback_path, false);
    }

    return fonts;
}
} // namespace manotete::engine::ui
