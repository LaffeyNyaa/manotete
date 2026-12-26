#include "manotete/game/recording/activity_identity.h"

#include "manotete/engine/platform/file.h"

namespace manotete::game::recording::detail {
activity_identity::activity_identity()
    : identity_token_(engine::platform::file::file_io::random_token(8)) {}

std::string_view activity_identity::token() {
    static const activity_identity instance;
    return instance.identity_token_;
}
} // namespace manotete::game::recording::detail
