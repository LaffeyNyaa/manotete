#include "manotete/tests/test_files.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"

namespace manotete::tests {
void ensure_parent(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");

    if (slash == std::string::npos) {
        return;
    }

    const std::string parent = path.substr(0, slash);

    if (parent.empty() ||
        manotete::engine::platform::file::file_io::is_directory(parent)) {
        return;
    }

    REQUIRE(manotete::engine::platform::file::file_io::make_dir(parent));
}

void write_file(const std::string &path, std::string_view text) {
    ensure_parent(path);
    REQUIRE(manotete::engine::platform::file::file_io::write_text(path, text));
}

void write_binary(const std::string &path,
                  const std::vector<std::uint8_t> &bytes) {
    ensure_parent(path);

    REQUIRE(manotete::engine::platform::file::file_io::write(path, bytes.data(),
                                                             bytes.size()));
}

std::vector<std::uint8_t> to_bytes(std::string_view text) {
    return {text.begin(), text.end()};
}
} // namespace manotete::tests
