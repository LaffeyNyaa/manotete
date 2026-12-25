#ifndef MANOTETE_GAME_ITEM_ITEM_IDENTITY_H
#define MANOTETE_GAME_ITEM_ITEM_IDENTITY_H

#include <string>
#include <string_view>

namespace manotete::game::item {
/// The machine's persistent player UUID, shared across every server it joins.
/// It lives in the user data directory and is created on first use.
class item_identity {
  public:
    /// The process-wide identity reached through one static instance.
    /// @throws std::runtime_error when the user directory or file I/O fails.
    /// @throws std::bad_alloc when allocating the UUID fails.
    [[nodiscard]] static item_identity &instance();

    /// The stored UUID, creating and saving a fresh one when the file is absent
    /// or unreadable.
    /// @throws std::runtime_error when the identity file cannot be written.
    /// @throws std::bad_alloc when allocating the UUID fails.
    [[nodiscard]] const std::string &uuid() const;

  private:
    item_identity();
    std::string uuid_;
};
} // namespace manotete::game::item

#endif // MANOTETE_GAME_ITEM_ITEM_IDENTITY_H
