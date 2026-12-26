#ifndef MANOTETE_GAME_EDITOR_PENDING_DELETION_H
#define MANOTETE_GAME_EDITOR_PENDING_DELETION_H

#include <string>

#include "manotete/game/editor/editor.h"

namespace manotete::game::editor::detail {
/// Carries out the delete action the editor's confirmation dialog approved: it
/// drops the textures the removed asset owned, deletes it from the store and
/// repairs the selection, in that order, so no screen repeats the sequence.
class pending_deletion {
  public:
    /// @param owner Game whose pending delete kind and index are read.
    explicit pending_deletion(core::game *owner);

    /// Runs the pending deletion; nothing happens when no delete is pending or
    /// the indexed entity has disappeared since the dialog opened.
    /// @throws std::bad_alloc when the store, a path or a log line allocates.
    void run() const;

  private:
    void drop(const std::string &relative) const;
    void character() const;
    void map() const;
    void expression() const;
    void scene() const;

    core::game *owner_;
};
} // namespace manotete::game::editor::detail

#endif // MANOTETE_GAME_EDITOR_PENDING_DELETION_H
