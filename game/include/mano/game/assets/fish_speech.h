#pragma once

#include <string>
#include <string_view>

namespace mano::game::assets {

/** Fish-only wire input; the display text and other speech backends never use
    these native delivery cues. */
struct fish_speech_plan {
    std::string model;
    std::string text;
};

/** The original bytes of the project voice document, embedded without text
    normalization so every platform uses the same authored presets. */
std::string_view fish_voice_source();

/** Matches by voice id and passes the preset's original model and control
    values to Fish; an unlisted id keeps the caller's model and text. */
fish_speech_plan plan_fish_speech(std::string_view provider,
                                  std::string_view model, std::string_view text,
                                  std::string_view reference_id);

} // namespace mano::game::assets
