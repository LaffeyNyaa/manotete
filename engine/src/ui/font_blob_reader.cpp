#include "manotete/engine/ui/font_blob_reader.h"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::ui::detail {
std::shared_ptr<const font_blob> font_blob_reader::read(const std::string &path,
                                                        bool required) {
    if (path.empty()) {
        return nullptr;
    }

    const auto report_unreadable = [&path, required] {
        if (required) {
            core::log_error(i18n::key::logFontUnreadable, path);
        } else {
            core::log_warning(i18n::key::logFontUnreadable, path);
        }
    };

    std::vector<std::uint8_t> bytes;

    try {
        bytes = platform::file::file_io::read(path);
    } catch (const std::runtime_error &) {
        report_unreadable();
        return nullptr;
    }

    if (bytes.empty()) {
        report_unreadable();
        return nullptr;
    }

    auto blob = std::make_shared<font_blob>();

    blob->bytes = std::move(bytes);

    return blob;
}
} // namespace manotete::engine::ui::detail
