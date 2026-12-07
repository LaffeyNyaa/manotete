#include "mano/tests/test_files.h"

#include <cstddef>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/platform/file.h"

namespace mano::tests {

void ensure_parent(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");

    if (slash == std::string::npos) {
        return;
    }

    const std::string parent = path.substr(0, slash);

    if (parent.empty() || mano::engine::platform::file::is_directory(parent)) {
        return;
    }

    REQUIRE(mano::engine::platform::file::make_dir(parent));
}

void write_file(const std::string &path, std::string_view text) {
    ensure_parent(path);
    REQUIRE(mano::engine::platform::file::write_text(path, text));
}

void write_binary(const std::string &path,
                  const std::vector<std::uint8_t> &bytes) {
    ensure_parent(path);

    REQUIRE(
        mano::engine::platform::file::write(path, bytes.data(), bytes.size()));
}

std::vector<std::uint8_t> to_bytes(std::string_view text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

} // namespace mano::tests
