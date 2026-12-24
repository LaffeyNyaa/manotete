#include "manotete/game/ui/lobby_host.h"

#include <memory>

#include "manotete/game/core/game.h"

namespace manotete::game::ui {
struct lobby_host::impl {
    core::game *owner;
};

lobby_host::lobby_host(core::game &owner_ref)
    : impl_(std::make_unique<impl>(&owner_ref)) {}

lobby_host::~lobby_host() = default;

core::game &lobby_host::owner() const { return *impl_->owner; }
} // namespace manotete::game::ui
