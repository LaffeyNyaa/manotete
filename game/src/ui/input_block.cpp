#include "manotete/game/ui/input_block.h"

#include "manotete/engine/ui/frame.h"

namespace manotete::game::ui {

struct input_block::impl {
    engine::ui::frame_state &frame;
    bool saved;

    explicit impl(engine::ui::frame_state &target)
        : frame(target), saved(target.interactive) {
        frame.interactive = false;
    }

    ~impl() { frame.interactive = saved; }
};

input_block::input_block(engine::ui::frame_state &frame)
    : impl_(std::make_unique<impl>(frame)) {}

input_block::~input_block() = default;

} // namespace manotete::game::ui
