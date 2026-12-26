#include "manotete/tests/scoped_env.h"

#include <cstdlib>
#include <exception>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/platform/env.h"

namespace manotete::tests {
namespace {
using engine::platform::env;

#ifdef _WIN32
void put_env_value(std::string_view name, std::string_view value) {
    _putenv((std::string(name) + '=' + std::string(value)).c_str());
}

void unset_env_value(std::string_view name) {
    _putenv((std::string(name) + '=').c_str());
}
#else
void put_env_value(std::string_view name, std::string_view value) {
    setenv(std::string(name).c_str(), std::string(value).c_str(), 1);
}

void unset_env_value(std::string_view name) {
    unsetenv(std::string(name).c_str());
}
#endif
} // namespace

scoped_env::scoped_env(std::string_view key,
                       std::optional<std::string_view> value)
    : name_(key), previous_(env::read_env(key)) {
    if (value) {
        put_env_value(name_, *value);
    } else {
        unset_env_value(name_);
    }
}

scoped_env::~scoped_env() {
    try {
        if (previous_) {
            put_env_value(name_, *previous_);
        } else {
            unset_env_value(name_);
        }
    } catch (...) {
        [[maybe_unused]] const std::exception_ptr ignored =
            std::current_exception();
    }
}
} // namespace manotete::tests
