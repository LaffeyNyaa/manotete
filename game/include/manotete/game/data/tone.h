#pragma once

namespace manotete::game::data {

/** Expressive tone a speaker asks from an online speech model; the local model
    has no instruction channel, so it always speaks `Default`. It lives apart
    from the character model because a script line stores one too, and the
    character model already includes the script header. */
enum class tts_tone {
    Default,
    Happy,
    Sad,
    Angry,
    Gentle,
    Excited,
    Fearful,
    Count
};

/** Returns the localized display label of an expressive tone. */
const char *tts_tone_label(tts_tone tone);

} // namespace manotete::game::data
