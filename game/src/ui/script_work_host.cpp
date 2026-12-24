#include "manotete/game/ui/script_work_host.h"

#include <memory>

#include "manotete/game/core/game.h"

namespace manotete::game::ui {
struct script_work_host::impl {
    core::game *owner;
};

script_work_host::script_work_host(core::game &owner_ref)
    : impl_(std::make_unique<impl>(&owner_ref)) {}

script_work_host::~script_work_host() = default;

core::game &script_work_host::owner() const { return *impl_->owner; }
} // namespace manotete::game::ui
