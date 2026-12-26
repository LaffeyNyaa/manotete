#include "manotete/game/about/embedded_documents.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/game/about/licenses_embedded.h"
#include "manotete/game/core/byte_cast.h"

namespace manotete::game::about::detail {
struct embedded_documents::impl {
    struct document_ref {
        std::size_t offset = 0;
        std::size_t raw_size = 0;
    };

    /// @param file Borrowed document name; caller keeps ownership.
    /// @return The arena slice this build carries for `file`, or nullopt.
    static std::optional<document_ref> find(std::string_view file) {
        const std::span table{
            static_cast<const embedded_license *>(embedded_licenses),
            embedded_license_count,
        };

        const auto found = std::ranges::find_if(
            table, [file](const auto &entry) { return entry.file == file; });

        if (found == table.end()) {
            return {};
        }

        return document_ref{
            .offset = found->offset,
            .raw_size = found->raw_size,
        };
    }

    /// Inflates the shared arena once; a failed inflate is remembered so a row
    /// keeps reporting its absence instead of retrying every frame.
    /// @return True when the arena holds every embedded document.
    /// @throws std::bad_alloc when the inflated arena is allocated.
    bool ensure_loaded() {
        if (failed) {
            return false;
        }

        if (!arena.empty()) {
            return true;
        }

        const engine::core::const_byte_span blob{
            std::as_bytes(
                std::span{static_cast<const unsigned char *>(licenses_blob),
                          licenses_blob_size}),
        };

        failed = !engine::platform::archive::archive_io::raw_inflate(
            blob, licenses_raw_size, arena);

        if (failed) {
            arena.clear();
        }

        return !failed;
    }

    std::vector<std::uint8_t> arena;
    bool failed = false;
};

embedded_documents::embedded_documents() : impl_(std::make_unique<impl>()) {}

embedded_documents::~embedded_documents() = default;

bool embedded_documents::contains(std::string_view file) {
    return impl::find(file).has_value();
}

embedded_documents &embedded_documents::instance() {
    static embedded_documents documents;
    return documents;
}

std::string_view embedded_documents::text(std::string_view file) {
    const std::optional<impl::document_ref> entry = impl::find(file);

    if (!entry.has_value()) {
        return {};
    }

    if (!impl_->ensure_loaded()) {
        return {};
    }

    const std::size_t end = entry->offset + entry->raw_size;

    if (end > impl_->arena.size()) {
        return {};
    }

    const std::span<const std::uint8_t> slice =
        std::span<const std::uint8_t>{impl_->arena}.subspan(entry->offset,
                                                            entry->raw_size);

    return std::string_view{
        core::as_chars(slice.data()),
        slice.size(),
    };
}
} // namespace manotete::game::about::detail
