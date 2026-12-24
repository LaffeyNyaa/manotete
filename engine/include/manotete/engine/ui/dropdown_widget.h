#ifndef MANOTETE_ENGINE_UI_DROPDOWN_WIDGET_H
#define MANOTETE_ENGINE_UI_DROPDOWN_WIDGET_H

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/widget_base.h"

namespace manotete::engine::ui {
/// Dropdown value buttons, option panels and their hit testing.
class dropdown_widget : public widget_base {
  public:
    dropdown_widget(frame &target, surface_painter &painter);
    ~dropdown_widget() override;

    dropdown_widget(const dropdown_widget &) = delete;
    dropdown_widget &operator=(const dropdown_widget &) = delete;
    dropdown_widget(dropdown_widget &&) = delete;
    dropdown_widget &operator=(dropdown_widget &&) = delete;

    /// Draws the value button of a dropdown and toggles its open flag;
    /// `opacity` fades it with the panel around it.
    /// @throws std::bad_alloc when a container grows.
    bool dropdown_button(widget_id id, const rect &box, std::string_view label,
                         bool &open, bool enabled = true, float opacity = 1.0F);

    /// Draws the option panel of a dropdown below its value button; `reveal`
    /// fades and slides the panel in from 0 (closed) to 1 (open).
    /// @throws std::bad_alloc when a container grows.
    void dropdown_panel(widget_id id, const rect &value_box,
                        const std::vector<std::string> &options, float reveal,
                        float opacity = 1.0F,
                        std::optional<std::size_t> current = std::nullopt,
                        bool appear = false);

    /// @return Picked option index, or -1 while nothing was picked.
    int dropdown_panel_pick(widget_id id, const rect &value_box,
                            std::size_t option_count);

    /// The area the option panel of a dropdown takes; callers that block or
    /// dismiss it need the same box the panel is drawn in, slide included.
    [[nodiscard]] rect dropdown_panel_box(const rect &value_box,
                                          std::size_t option_count,
                                          float reveal = 1.0F) const;

  private:
    friend struct impl;
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_DROPDOWN_WIDGET_H
