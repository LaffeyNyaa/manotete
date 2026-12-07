#include "mano/tests/test_i18n.h"

#include "mano/engine/i18n/locale.h"

namespace mano::tests {

std::string localized(std::string_view key) {
    return std::string(mano::engine::i18n::tr(key));
}

std::string message_named(std::string_view key, const std::string &name) {
    return mano::engine::i18n::format(key, name.c_str());
}

} // namespace mano::tests
