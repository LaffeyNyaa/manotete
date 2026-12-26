#include "manotete/engine/platform/archive.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive_format.h"

namespace manotete::engine::platform::archive {
namespace {
constexpr std::array device_names = std::to_array<std::string_view>({
    "con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
    "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
    "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
});

/// Windows resolves a device name whatever extension follows it, so the
/// comparison stops at the first dot; a segment naming one would land on a
/// device instead of a file under the archive root.
bool reserved_device(std::string_view part) {
    const std::string_view base = part.substr(0, part.find('.'));

    return std::ranges::any_of(device_names, [base](std::string_view device) {
        return base.size() == device.size() &&
               std::ranges::equal(base, device, [](char left, char right) {
                   return core::ascii_lower(left) == right;
               });
    });
}

bool rejected_segment(std::string_view part) {
    if (part.empty() || part == "." || part == ".." ||
        part.find(':') != std::string_view::npos) {
        return true;
    }

    // Windows silently drops a trailing dot or space, so a name carrying one
    // would resolve to a different entry than the one an archive listed.
    if (part.back() == '.' || part.back() == ' ') {
        return true;
    }

    const bool control = std::ranges::any_of(part, [](char value) {
        const auto byte = static_cast<unsigned char>(value);
        return byte < 0x20U || byte == 0x7FU;
    });

    return control || reserved_device(part);
}
} // namespace

bool archive_io::archive_io::read(const std::string &path,
                                  std::vector<entry> &entries) {
    return detail::zip_reader::read_zip(path, entries);
}

bool archive_io::archive_io::write(const std::string &path,
                                   const std::vector<entry> &entries) {
    return detail::zip_writer::write_zip(path, entries);
}

bool archive_io::archive_io::safe_relative(const std::string &value) {
    if (value.empty() || value.front() == '/' || value.front() == '\\') {
        return false;
    }

    const std::string_view whole{value};
    std::size_t start = 0;

    while (start <= value.size()) {
        // Both separators split segments: a backslash names a directory on
        // Windows, so treating it as an ordinary character would let it carry
        // a traversal past this check.
        const std::size_t slash = value.find_first_of("/\\", start);

        const std::size_t end =
            slash == std::string::npos ? value.size() : slash;

        if (rejected_segment(whole.substr(start, end - start))) {
            return false;
        }

        if (slash == std::string::npos) {
            break;
        }

        start = slash + 1;
    }

    return true;
}
} // namespace manotete::engine::platform::archive
