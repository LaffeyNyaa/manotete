#ifndef MANOTETE_ENGINE_UI_FRAME_METRICS_H
#define MANOTETE_ENGINE_UI_FRAME_METRICS_H

#include <memory>

#include "manotete/engine/ui/frame_metrics_types.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// Geometry and timing shared by every widget in one frame.
class frame_metrics {
  public:
    frame_metrics();
    ~frame_metrics();
    frame_metrics(const frame_metrics &) = delete;
    frame_metrics &operator=(const frame_metrics &) = delete;
    frame_metrics(frame_metrics &&) = delete;
    frame_metrics &operator=(frame_metrics &&) = delete;

    /// Publishes the window extent and frame delta, and derives the viewport in
    /// dp covering the whole window.
    void reset(const metrics_values &values);

    [[nodiscard]] float scale() const;
    [[nodiscard]] float dt() const;
    [[nodiscard]] int dp_width() const;
    [[nodiscard]] int dp_height() const;
    [[nodiscard]] int pixel_width() const;
    [[nodiscard]] int pixel_height() const;
    [[nodiscard]] rect viewport() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FRAME_METRICS_H
