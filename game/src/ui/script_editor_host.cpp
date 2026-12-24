#include "manotete/game/ui/script_editor_host.h"

#include <memory>

#include "manotete/game/core/game.h"

namespace manotete::game::ui {
struct script_editor_host::impl {
    core::game *owner;
};

script_editor_host::script_editor_host(core::game &owner_ref)
    : impl_(std::make_unique<impl>(&owner_ref)) {}

script_editor_host::~script_editor_host() = default;

core::game &script_editor_host::owner() const { return *impl_->owner; }
} // namespace manotete::game::ui
