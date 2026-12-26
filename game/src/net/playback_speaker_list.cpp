#include "manotete/game/net/playback_speaker_list.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace manotete::game::net::detail {
namespace {
play::character runtime_speaker(const data::store &store,
                                const data::character &source) {
    play::character character;

    character.id = source.id;
    character.name = source.name;
    character.color = source.color;
    character.gender = source.gender;
    character.humanoid = source.humanoid;
    character.speech_language = source.speech_language;
    character.terms = source.terms;
    character.voice_rel = source.voice;
    character.voice = store.path(source.voice);
    character.fish_audio_voice = source.fish_audio_voice;
    character.loaded = true;

    return character;
}
} // namespace

std::uint32_t
playback_speaker_list::index_of(std::vector<play::character> &speakers,
                                const data::store &store,
                                const data::character &source) {
    for (std::size_t index = 0; index < speakers.size(); ++index) {
        if (speakers.at(index).id == source.id) {
            return static_cast<std::uint32_t>(index);
        }
    }

    speakers.push_back(runtime_speaker(store, source));

    return static_cast<std::uint32_t>(speakers.size() - 1);
}
} // namespace manotete::game::net::detail
