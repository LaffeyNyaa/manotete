#include "mano/tests/test_temp_dir.h"

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

namespace mano::tests {

std::string make_temp_dir() {
    namespace fs = std::filesystem;
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<int> dist(0, 999999);

    for (;;) {
        const fs::path base = fs::temp_directory_path() /
                              ("manotete_test_" + std::to_string(dist(rng)));

        std::error_code error;

        if (error) {
            throw std::system_error(error);
        }

        if (fs::create_directory(base, error)) {
            return base.string();
        }
    }
}

void remove_temp_dir(const std::string &path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
}

} // namespace mano::tests
