#include "manotete/game/recording/package_json_io.h"

#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/recording_text.h"

namespace manotete::game::recording {
namespace {
namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

struct package_json_io_io {
    static bool fail(std::string *error, std::string_view key) {
        if (error != nullptr) {
            *error = localized(key);
        }

        return false;
    }
};
} // namespace

struct package_json_io::impl {
    std::string text;
    std::error_code code;
};

package_json_io::package_json_io() : impl_(std::make_unique<impl>()) {}

package_json_io::~package_json_io() = default;

bool package_json_io::read_json(const std::string &directory,
                                std::string_view name, json &out,
                                std::string *error) {
    const std::string path =
        engine::platform::file::join({.directory = directory, .name = name});

    if (!engine::platform::file::file_io::exists(path)) {
        return package_json_io_io::fail(error,
                                        engine::i18n::key::packageErrorOpen);
    }

    try {
        impl_->text = engine::platform::file::file_io::read_text(path);
    } catch (const std::exception &) {
        return package_json_io_io::fail(error,
                                        engine::i18n::key::packageErrorOpen);
    }

    json root = json::parse(impl_->text, nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return package_json_io_io::fail(error,
                                        engine::i18n::key::packageErrorFormat);
    }

    out = std::move(root);
    return true;
}

bool package_json_io::write_json(const std::string &directory,
                                 std::string_view name, const json &root,
                                 std::string *error) {
    if (!ensure_directory(directory, error)) {
        return false;
    }

    const std::string path =
        engine::platform::file::join({.directory = directory, .name = name});

    try {
        engine::platform::file::file_io::write_atomic_text(path, root.dump(2));
    } catch (const std::exception &) {
        return package_json_io_io::fail(error,
                                        engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool package_json_io::ensure_directory(const std::string &directory,
                                       std::string *error) {
    impl_->code.clear();

    fs::create_directories(
        engine::platform::file::file_io::native_path(directory), impl_->code);

    if (impl_->code) {
        return package_json_io_io::fail(error,
                                        engine::i18n::key::packageErrorSave);
    }

    return true;
}
} // namespace manotete::game::recording
