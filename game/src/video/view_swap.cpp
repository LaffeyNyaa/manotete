#include "manotete/game/video/view_swap.h"

#include <memory>
#include <utility>

#include "manotete/game/core/state.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::video::export_detail {
struct view_swap::impl {
    core::state &game;
    std::unique_ptr<ui::script_state> saved;
    std::unique_ptr<ui::script_state> &owner;

    impl(core::state &target, std::unique_ptr<ui::script_state> &state_owner)
        : game(target), saved(std::move(target.script_view)),
          owner(state_owner) {
        game.script_view = std::move(owner);
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    ~impl() {
        owner = std::move(game.script_view);
        game.script_view = std::move(saved);
    }
};

view_swap::view_swap(core::state &game,
                     std::unique_ptr<ui::script_state> &owner)
    : impl_(std::make_unique<impl>(game, owner)) {}

view_swap::~view_swap() = default;
} // namespace manotete::game::video::export_detail
