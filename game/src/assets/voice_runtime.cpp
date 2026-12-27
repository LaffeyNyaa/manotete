#include "manotete/game/assets/voice_runtime.h"

namespace manotete::game::assets {
bool voice_runtime::is_cancelled() const { return cancelled.load(); }

bool voice_runtime::local_needed() const {
    return load_translation && !mt_online;
}
} // namespace manotete::game::assets
