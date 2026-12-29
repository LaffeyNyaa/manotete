#include "manotete/game/net/trigger_jitter_source.h"

#include "manotete/game/net/net_util.h"

uint64_t mano_trigger_jitter_draw(const void *owner) {
    return mano_net_jitter(owner, MANO_TRIGGER_JITTER_MIN_MS,
                           MANO_TRIGGER_JITTER_MAX_MS);
}
