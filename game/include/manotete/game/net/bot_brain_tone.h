#ifndef MANOTETE_GAME_NET_BOT_BRAIN_TONE_H
#define MANOTETE_GAME_NET_BOT_BRAIN_TONE_H

#include <string>
#include <string_view>

#include "manotete/game/data/model.h"

namespace manotete::game::net {
/// One delivery tone the model may name: the English token the tool accepts,
/// in the order the schema lists it, and the tone it selects.
struct tone_token_entry {
    std::string_view token;
    data::tts_tone tone;
};

std::string tone_token_list();

const tone_token_entry *tone_token_find(std::string_view token);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOT_BRAIN_TONE_H
