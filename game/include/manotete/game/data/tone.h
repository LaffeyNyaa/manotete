#ifndef MANOTETE_GAME_DATA_TONE_H
#define MANOTETE_GAME_DATA_TONE_H

#include <array>
#include <cstdint>
#include <string_view>

namespace manotete::game::data {
/** Expressive tone a speaker asks from an online speech model; a model that
    documents no instruction channel always speaks `Default`. It lives apart
    from the character model because a script line stores one too, and the
    character model already includes the script header. */
enum class tts_tone : std::uint8_t {
    Default,
    Happy,
    Sad,
    Angry,
    Gentle,
    Excited,
    Fearful,
    Count,
};

/** The tones the menus offer as choices, every real enumerator in declaration
    order, listed as enumerators so a screen never builds an option by casting
    a raw index into the enum. */
inline constexpr std::array<tts_tone, 7> tts_tone_values{
    tts_tone::Default, tts_tone::Happy,   tts_tone::Sad,     tts_tone::Angry,
    tts_tone::Gentle,  tts_tone::Excited, tts_tone::Fearful,
};

/** Returns the localized display label of an expressive tone. */
std::string_view tts_tone_label(tts_tone tone);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_TONE_H
