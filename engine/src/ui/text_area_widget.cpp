#include "manotete/engine/ui/text_area_widget.h"

#include <algorithm>
#include <memory>

#include "manotete/engine/ui/text_area_editor.h"
#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
struct text_area_widget::impl {
    text_area_editor editor;
    text_area_session configured;
    class frame &frame;

    impl(class frame &target, surface_painter &painter,
         text_field_widget &fields)
        : editor(target, &painter, &fields), frame(target) {}
};

text_area_widget::text_area_widget(frame &target, surface_painter &painter)
    : widget_base(target, painter),
      impl_(std::make_unique<impl>(
          target, painter,
          static_cast<text_field_widget &>(target.text_fields()))) {}

text_area_widget::~text_area_widget() = default;

text_input_result text_area_widget::text_area(widget_id id, const rect &box,
                                              std::string &text,
                                              std::size_t max_length,
                                              bool enabled, float opacity) {
    impl_->configured = {
        .frame = &frame_,
        .id = id,
        .text = &text,
        .state = &frame_.state(id),
        .max_length = max_length,
        .enabled = enabled,
        .box = box,
        .style = make_text_style(theme::body_size, theme::body_text,
                                 text_align::Left),
        .alpha = std::clamp(opacity, 0.0F, 1.0F),
    };

    impl_->configured.style.wrap = true;

    impl_->editor.bind(impl_->configured);
    return impl_->editor.run();
}
} // namespace manotete::engine::ui
