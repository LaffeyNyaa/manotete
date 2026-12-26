#ifndef MANOTETE_GAME_RECORDING_ACTIVITY_IDENTITY_H
#define MANOTETE_GAME_RECORDING_ACTIVITY_IDENTITY_H

#include <string>
#include <string_view>

namespace manotete::game::recording::detail {
/// This process's lock identity, created once: every activity lock is named
/// after it, so two instances sharing one recordings folder never believe they
/// hold each other's recording.
class activity_identity {
  public:
    /// @return The token naming every activity lock this process holds.
    /// @throws std::bad_alloc when the first call creates the token.
    static std::string_view token();

  private:
    activity_identity();

    std::string identity_token_;
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_ACTIVITY_IDENTITY_H
