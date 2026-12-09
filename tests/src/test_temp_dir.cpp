#include "manotete/tests/test_temp_dir.h"

#include <filesystem>
#include <memory>
#include <random>
#include <stdexcept>
#include <system_error>

namespace manotete::tests {

namespace {

constexpr int temp_dir_attempts = 128;

std::string create_temp_dir() {
    namespace fs = std::filesystem;

    static std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<int> dist(0, 999999);

    for (int attempt = 0; attempt < temp_dir_attempts; ++attempt) {
        const fs::path base = fs::temp_directory_path() /
                              ("manotete_test_" + std::to_string(dist(rng)));

        std::error_code error;

        if (fs::create_directory(base, error)) {
            return base.string();
        }

        if (error) {
            throw std::system_error(error);
        }
    }

    throw std::runtime_error("failed to create a unique temporary directory");
}

} // namespace

struct temp_dir::impl {
    std::string path;
};

temp_dir::temp_dir() : impl_(std::make_unique<impl>()) {
    impl_->path = create_temp_dir();
}

temp_dir::~temp_dir() { remove_temp_dir(impl_->path); }

const std::string &temp_dir::path() const { return impl_->path; }

std::string make_temp_dir() { return create_temp_dir(); }

void remove_temp_dir(const std::string &path) {
    std::error_code error;
    std::filesystem::remove_all(path, error);
}

} // namespace manotete::tests
