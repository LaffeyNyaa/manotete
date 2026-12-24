#include "manotete/engine/platform/archive.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/platform/archive_format.h"

namespace manotete::engine::platform::archive {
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
        const std::size_t slash = value.find_first_of("/\\", start);

        const std::size_t end =
            slash == std::string::npos ? value.size() : slash;

        const std::string_view part = whole.substr(start, end - start);

        if (part.empty() || part == "." || part == ".." ||
            part.find(':') != std::string_view::npos) {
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
