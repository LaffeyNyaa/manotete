#include "manotete/tests/test_i18n.h"

#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"

namespace manotete::tests {
std::string localized(std::string_view key) {
    return std::string(manotete::engine::i18n::tr(key));
}

std::string message_named(std::string_view key, const std::string &name) {
    return manotete::engine::i18n::format(key, name.c_str());
}
} // namespace manotete::tests
