#include "manotete/game/ui/panel_block.h"

#include <cstddef>
#include <memory>
#include <optional>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/input_block.h"

namespace manotete::game::ui {
struct panel_block::impl {
    engine::ui::frame &frame;
    std::optional<input_block> block;

    explicit impl(engine::ui::frame &target) : frame(target) {}
};

panel_block::panel_block(engine::ui::frame &frame)
    : impl_(std::make_unique<impl>(frame)) {}

panel_block::~panel_block() = default;

void panel_block::cover(bool open, const engine::ui::rect &value_box,
                        std::size_t option_count) {
    if (impl_->block || !open || !impl_->frame.focus().interactive()) {
        return;
    }

    if (impl_->frame.dropdowns()
            .dropdown_panel_box(value_box, option_count)
            .contains(impl_->frame.pointer().mouse())) {
        impl_->block.emplace(impl_->frame);
    }
}
} // namespace manotete::game::ui
