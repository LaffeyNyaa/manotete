#ifndef MANOTETE_ENGINE_ONLINE_FISHAUDIO_TYPES_H
#define MANOTETE_ENGINE_ONLINE_FISHAUDIO_TYPES_H

#include <string>

namespace manotete::engine::online {
/// One Fish speech request: the key, model, text and speaker reference id,
/// bundled because four adjacent strings let a model land in the voice slot.
struct fishaudio_speech {
    std::string api_key;
    std::string model;
    std::string text;
    std::string voice;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_FISHAUDIO_TYPES_H
