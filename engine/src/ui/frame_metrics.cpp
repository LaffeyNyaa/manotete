#include "manotete/engine/ui/frame_metrics.h"

namespace manotete::engine::ui {
struct frame_metrics::impl {
    float scale = 1.0F;
    float dt = 0.0F;
    int dp_width = 0;
    int dp_height = 0;
    int pixel_width = 0;
    int pixel_height = 0;
    rect viewport;
};

frame_metrics::frame_metrics() : impl_(std::make_unique<impl>()) {}

frame_metrics::~frame_metrics() = default;

void frame_metrics::reset(const metrics_values &values) {
    impl_->scale = values.scale;
    impl_->dt = values.dt;
    impl_->dp_width = values.dp_width;
    impl_->dp_height = values.dp_height;
    impl_->pixel_width = values.pixel_width;
    impl_->pixel_height = values.pixel_height;

    impl_->viewport = {
        .x = 0.0F,
        .y = 0.0F,
        .w = static_cast<float>(values.dp_width),
        .h = static_cast<float>(values.dp_height),
    };
}

float frame_metrics::scale() const { return impl_->scale; }

float frame_metrics::dt() const { return impl_->dt; }

int frame_metrics::dp_width() const { return impl_->dp_width; }

int frame_metrics::dp_height() const { return impl_->dp_height; }

int frame_metrics::pixel_width() const { return impl_->pixel_width; }

int frame_metrics::pixel_height() const { return impl_->pixel_height; }

rect frame_metrics::viewport() const { return impl_->viewport; }
} // namespace manotete::engine::ui
