#ifndef MANOTETE_ENGINE_UI_MODAL_SCOPE_H
#define MANOTETE_ENGINE_UI_MODAL_SCOPE_H

#include <memory>

#include "manotete/engine/ui/frame.h"

namespace manotete::engine::ui {
/// Opens a modal for the rest of its scope: dims the frame behind it and, while
/// `block_input` holds, keeps the content drawn underneath from reacting, which
/// returns when the scope ends.
class modal_scope {
  public:
    modal_scope(frame &target, float opacity, bool block_input);
    ~modal_scope();

    modal_scope(const modal_scope &) = delete;
    modal_scope &operator=(const modal_scope &) = delete;
    modal_scope(modal_scope &&) = delete;
    modal_scope &operator=(modal_scope &&) = delete;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_MODAL_SCOPE_H
