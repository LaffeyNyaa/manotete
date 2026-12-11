#include "manotete/engine/ui/font_set.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/font.h"

namespace manotete::engine::ui {
namespace {
constexpr std::size_t read_chunk_size = static_cast<std::size_t>(64u) * 1024u;

/** `required` marks the body font: losing it leaves the interface with no text
    at all, so that failure is an error rather than a degradation. */
void report_unreadable(const std::string &path, bool required) {
    if (required) {
        core::log_error(i18n::key::logFontUnreadable, path.c_str());
    } else {
        core::log_warning(i18n::key::logFontUnreadable, path.c_str());
    }
}

std::shared_ptr<const font_blob> read_blob(const std::string &path,
                                           bool required) {
    if (path.empty()) {
        return nullptr;
    }

    FILE *file = std::fopen(path.c_str(), "rb");

    if (file == nullptr) {
        report_unreadable(path, required);

        return nullptr;
    }

    std::vector<std::uint8_t> bytes;
    std::uint8_t chunk[read_chunk_size] = {};
    std::size_t read = 0;

    while ((read = std::fread(chunk, 1, sizeof(chunk), file)) > 0) {
        bytes.insert(bytes.end(), chunk, chunk + read);
    }

    const bool failed = std::ferror(file) != 0;

    (void)std::fclose(file);

    if (failed || bytes.empty()) {
        report_unreadable(path, required);

        return nullptr;
    }

    auto blob = std::make_shared<font_blob>();
    blob->bytes = std::move(bytes);
    return blob;
}
} // namespace

font_set load_font_set() {
    const std::string body_path = find_body_path();
    const std::string title_path = find_title_path();
    const std::string fallback_path = find_fallback_path();

    font_set fonts;
    fonts.body = read_blob(body_path, true);

    // Two roles that name one file share one blob, so the file is read once and
    // every rasterizer opens its faces on the same bytes.
    fonts.title = title_path.empty() || title_path == body_path
                      ? fonts.body
                      : read_blob(title_path, false);

    if (fallback_path.empty() || fallback_path == body_path) {
        fonts.fallback = fonts.body;
    } else if (fallback_path == title_path) {
        fonts.fallback = fonts.title;
    } else {
        fonts.fallback = read_blob(fallback_path, false);
    }

    return fonts;
}
} // namespace manotete::engine::ui
