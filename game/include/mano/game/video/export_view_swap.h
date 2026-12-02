#pragma once

#include "mano/game/core/state.h"
#include "mano/game/ui/state.h"

namespace mano::game::video::export_detail {

/** Points `game.script_view` at one script state for the duration of a block,
    restoring the editor's state even when drawing throws. */
class view_swap {
  public:
    view_swap(core::state &game, ui::script_state *view)
        : game_(game), saved_(game.script_view.release()) {
        game_.script_view.reset(view);
    }

    ~view_swap() {
        game_.script_view.release();
        game_.script_view.reset(saved_);
    }

    view_swap(const view_swap &) = delete;
    view_swap &operator=(const view_swap &) = delete;

  private:
    core::state &game_;
    ui::script_state *saved_;
};

} // namespace mano::game::video::export_detail
