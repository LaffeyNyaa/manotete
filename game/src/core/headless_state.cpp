#include <memory>

#include "manotete/game/core/game.h"
#include "manotete/game/core/headless.h"

namespace manotete::game::core {
state_handle open_headless_state() { return std::make_unique<game>(); }
} // namespace manotete::game::core
