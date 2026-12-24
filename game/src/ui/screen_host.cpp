#include "manotete/game/ui/screen_host.h"

#include <memory>

#include "manotete/game/core/game.h"

namespace manotete::game::ui {
struct screen_host::impl {
    core::game *owner;
};

screen_host::screen_host(core::game &owner_ref)
    : impl_(std::make_unique<impl>(&owner_ref)) {}

screen_host::~screen_host() = default;

core::game &screen_host::owner() const { return *impl_->owner; }
} // namespace manotete::game::ui
