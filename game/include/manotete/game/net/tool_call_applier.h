#ifndef MANOTETE_GAME_NET_TOOL_CALL_APPLIER_H
#define MANOTETE_GAME_NET_TOOL_CALL_APPLIER_H

#include <cstdint>
#include <memory>
#include <vector>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"

namespace manotete::game::net::detail {
/// Turns the tool calls of one reply into room actions against the scene the
/// bot stood in when it replied, so no call can move it somewhere the room
/// would refuse. Scene names resolve the way a peer's move does, an unparsable
/// argument or an unknown tool becomes a failure result instead of an
/// exception, and the character's own preset list decides which preset a call
/// may name.
class tool_call_applier {
  public:
    /// @param map_data Borrowed map the scene names resolve against; must
    /// outlive the applier.
    /// @param scene The scene the bot stood in when it replied.
    /// @param repertoire Borrowed pre-authored lines of the bot's character;
    /// must outlive the applier.
    tool_call_applier(const data::map &map_data, std::int32_t scene,
                      const bot_repertoire &repertoire);

    ~tool_call_applier();
    tool_call_applier(const tool_call_applier &) = delete;
    tool_call_applier &operator=(const tool_call_applier &) = delete;
    tool_call_applier(tool_call_applier &&) = delete;
    tool_call_applier &operator=(tool_call_applier &&) = delete;

    /// What all of `calls` ask the room to do, with one feedback text per call
    /// in call order.
    /// @throws std::bad_alloc when recording the tool results allocates.
    [[nodiscard]] bot_action
    apply(const std::vector<engine::online::chat_tool_call> &calls) const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_TOOL_CALL_APPLIER_H
