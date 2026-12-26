#include "manotete/game/ui/voice_completion_queue.h"

#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

namespace manotete::game::ui::detail {
voice_completion_queue &voice_completion_queue::instance() {
    static voice_completion_queue queue;
    return queue;
}

void voice_completion_queue::post(
    online_config_fields::voices_detail::voice_completion completion) {
    const std::scoped_lock lock(mutex);
    completions.push_back(std::move(completion));
}

std::vector<online_config_fields::voices_detail::voice_completion>
voice_completion_queue::take(std::string_view screen) {
    std::vector<online_config_fields::voices_detail::voice_completion> taken;

    const std::scoped_lock lock(mutex);

    for (std::size_t index = 0; index < completions.size();) {
        if (completions.at(index).screen == screen) {
            taken.push_back(std::move(completions.at(index)));

            completions.erase(completions.begin() +
                              static_cast<std::ptrdiff_t>(index));
        } else {
            ++index;
        }
    }

    return taken;
}
} // namespace manotete::game::ui::detail
