#ifndef MANOTETE_ENGINE_UI_TAB_STRIP_WIDGET_H
#define MANOTETE_ENGINE_UI_TAB_STRIP_WIDGET_H

#include <memory>
#include <span>
#include <string_view>

#include "manotete/engine/ui/widget_base.h"

namespace manotete::engine::ui {
/// Underline tab strips with an eased selection indicator.
class tab_strip_widget : public widget_base {
  public:
    tab_strip_widget(frame &target, surface_painter &painter);
    ~tab_strip_widget() override;

    tab_strip_widget(const tab_strip_widget &) = delete;
    tab_strip_widget &operator=(const tab_strip_widget &) = delete;
    tab_strip_widget(tab_strip_widget &&) = delete;
    tab_strip_widget &operator=(tab_strip_widget &&) = delete;

    /// Draws a strip of underline tabs and returns the index whose press
    /// completed inside its own box this frame, or -1 when nothing was picked.
    /// @throws std::bad_alloc when a container grows.
    int tab_strip(widget_id id, const rect &row, int selected,
                  std::span<const std::string_view> labels,
                  float gap = tab_strip_gap);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TAB_STRIP_WIDGET_H
