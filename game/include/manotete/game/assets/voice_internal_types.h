#ifndef MANOTETE_GAME_ASSETS_VOICE_INTERNAL_TYPES_H
#define MANOTETE_GAME_ASSETS_VOICE_INTERNAL_TYPES_H

#include <string>

#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice_pipeline.h"

namespace manotete::game::assets {
/// One item the worker thread took off the runtime: either a stop signal, a
/// sample to prepare, or an utterance to run, with the model it needs.
struct worker_unit {
    bool stop = false;
    bool prepare = false;
    voice_detail::voice_request request;
    std::string speaker_path;
    engine::inference::bridge *model = nullptr;
};
} // namespace manotete::game::assets

#endif // MANOTETE_GAME_ASSETS_VOICE_INTERNAL_TYPES_H
