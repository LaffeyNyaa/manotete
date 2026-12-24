#include "manotete/engine/ui/deferred_layers.h"

#include <functional>
#include <utility>
#include <vector>

namespace manotete::engine::ui {
struct deferred_layers::impl {
    std::vector<std::function<void()>> popups;
    std::vector<std::function<void()>> readouts;
};

deferred_layers::deferred_layers() : impl_(std::make_unique<impl>()) {}

deferred_layers::~deferred_layers() = default;

void deferred_layers::queue_popup(std::function<void()> callback) {
    impl_->popups.emplace_back(std::move(callback));
}

void deferred_layers::queue_readout(std::function<void()> callback) {
    impl_->readouts.emplace_back(std::move(callback));
}

std::vector<std::function<void()>> deferred_layers::take_popups() {
    std::vector<std::function<void()>> taken;
    taken.swap(impl_->popups);
    return taken;
}

std::vector<std::function<void()>> deferred_layers::take_readouts() {
    std::vector<std::function<void()>> taken;
    taken.swap(impl_->readouts);
    return taken;
}

void deferred_layers::clear_popups() { impl_->popups.clear(); }

bool deferred_layers::has_popups() const { return !impl_->popups.empty(); }
} // namespace manotete::engine::ui
