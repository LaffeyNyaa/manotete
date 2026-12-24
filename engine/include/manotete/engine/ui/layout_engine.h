#ifndef MANOTETE_ENGINE_UI_LAYOUT_ENGINE_H
#define MANOTETE_ENGINE_UI_LAYOUT_ENGINE_H

#include <cstddef>
#include <memory>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Layout geometry and the clip-stack depth of open scroll regions.
class layout_engine {
  public:
    layout_engine();
    ~layout_engine();
    layout_engine(const layout_engine &) = delete;
    layout_engine &operator=(const layout_engine &) = delete;
    layout_engine(layout_engine &&) = delete;
    layout_engine &operator=(layout_engine &&) = delete;

    void begin_scroll(draw_list &target, const rect &box);

    /// Pops one clip only while a region is open, so a region that returned
    /// early cannot leave every later region clipped.
    void end_scroll(draw_list &target);

    void reset_depth();
    [[nodiscard]] int scroll_depth() const;

    [[nodiscard]] static rect panel_box(const frame_metrics &metrics,
                                        const panel_request &request);

    [[nodiscard]] static rect dropdown_panel_box(const frame_metrics &metrics,
                                                 const rect &value_box,
                                                 std::size_t option_count,
                                                 float reveal = 1.0F);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_LAYOUT_ENGINE_H
