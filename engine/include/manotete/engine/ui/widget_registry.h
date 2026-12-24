#ifndef MANOTETE_ENGINE_UI_WIDGET_REGISTRY_H
#define MANOTETE_ENGINE_UI_WIDGET_REGISTRY_H

#include <memory>

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Per-widget animation and editing state kept between frames.
class widget_registry {
  public:
    widget_registry();
    ~widget_registry();
    widget_registry(const widget_registry &) = delete;
    widget_registry &operator=(const widget_registry &) = delete;
    widget_registry(widget_registry &&) = delete;
    widget_registry &operator=(widget_registry &&) = delete;

    widget_state &state(widget_id id);
    void clear();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_WIDGET_REGISTRY_H
