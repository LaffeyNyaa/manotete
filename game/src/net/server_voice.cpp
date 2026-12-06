#include "mano/game/net/server.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "mano/game/data/model.h"
#include "mano/game/net/server_internal.h"
#include "mano/game/text/language.h"

namespace mano::game::net {
namespace {

/** Collects the glossary terms that appear in `text`. */
std::vector<data::term> match_terms(std::string_view text,
                                    const std::vector<data::term> &terms) {
    std::vector<data::term> matched;

    for (const data::term &term_data : terms) {
        if (!term_data.source.empty() &&
            text.find(term_data.source) != std::string_view::npos) {
            matched.push_back(term_data);
        }
    }

    return matched;
}

} // namespace

namespace server_detail {

std::uint32_t synthesize(session &session_data, std::uint32_t speaker,
                         std::int32_t scene, const std::string &text,
                         const session_character &character_data,
                         data::tts_tone tone) {
    std::string_view language = text::guess_language(text);
    std::string_view target_language;
    std::vector<data::term> terms;

    if (session_data.voice_translation &&
        character_data.speech_language > data::tts_language::Original &&
        character_data.speech_language < data::tts_language::Count) {
        const std::string_view code{
            data::tts_code(character_data.speech_language)};

        if (language != code) {
            language = code;

            target_language = data::tts_name(character_data.speech_language);
            terms = match_terms(text, character_data.terms);
        }
    }

    return session_data.voice->enqueue(
        speaker, scene, text, character_data.voice, std::string{language},

        std::string{target_language}, terms.data(), terms.size(),
        character_data.fish_audio_voice, tone);
}

} // namespace server_detail
} // namespace mano::game::net
