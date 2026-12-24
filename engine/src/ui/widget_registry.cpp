#include "manotete/engine/ui/widget_registry.h"

#include <unordered_map>

namespace manotete::engine::ui {
struct widget_registry::impl {
    std::unordered_map<widget_id, widget_state> widgets;
};

widget_registry::widget_registry() : impl_(std::make_unique<impl>()) {}

widget_registry::~widget_registry() = default;

widget_state &widget_registry::state(widget_id id) {
    return impl_->widgets[id];
}

void widget_registry::clear() { impl_->widgets.clear(); }
} // namespace manotete::engine::ui
