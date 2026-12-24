#include "manotete/game/ui/editor_host.h"

#include <memory>

#include "manotete/game/core/game.h"

namespace manotete::game::ui {
struct editor_host::impl {
    core::game *owner;
};

editor_host::editor_host(core::game &owner_ref)
    : impl_(std::make_unique<impl>(&owner_ref)) {}

editor_host::~editor_host() = default;

core::game &editor_host::owner() const { return *impl_->owner; }
} // namespace manotete::game::ui
