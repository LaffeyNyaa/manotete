#include "manotete/engine/ui/modal_scope.h"

#include <memory>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/surface_painter.h"

namespace manotete::engine::ui {
struct modal_scope::impl {
    frame &target;
    bool blocking;
    bool saved;

    impl(frame &owner, float opacity, bool block_input)
        : target(owner), blocking(block_input),
          saved(block_input ? owner.focus().interactive() : true) {
        target.surfaces().modal_backdrop(opacity);

        if (blocking) {
            target.focus().set_interactive(false);
        }
    }

    ~impl() {
        if (blocking) {
            target.focus().set_interactive(saved);
        }
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;
};

modal_scope::modal_scope(frame &target, float opacity, bool block_input)
    : impl_(std::make_unique<impl>(target, opacity, block_input)) {}

modal_scope::~modal_scope() = default;
} // namespace manotete::engine::ui
