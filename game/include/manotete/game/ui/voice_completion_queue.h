#ifndef MANOTETE_GAME_UI_VOICE_COMPLETION_QUEUE_H
#define MANOTETE_GAME_UI_VOICE_COMPLETION_QUEUE_H

#include <cstddef>
#include <mutex>
#include <string_view>
#include <vector>

#include "manotete/game/ui/online_config_voices.h"

namespace manotete::game::ui::detail {
/// Handoffs between a finished voice worker and the screen that queued it; the
/// worker runs on a background task, so the queue needs its own lock.
class voice_completion_queue {
  public:
    static voice_completion_queue &instance();

    /// Queues one finished operation for the screen that opened it.
    /// @throws std::bad_alloc when the queue grows.
    void post(online_config_fields::voices_detail::voice_completion completion);

    /// Takes every completion queued by `screen`, leaving the rest queued.
    /// @throws std::bad_alloc when the taken list grows.
    std::vector<online_config_fields::voices_detail::voice_completion>
    take(std::string_view screen);

  private:
    std::mutex mutex;

    std::vector<online_config_fields::voices_detail::voice_completion>
        completions;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_VOICE_COMPLETION_QUEUE_H
