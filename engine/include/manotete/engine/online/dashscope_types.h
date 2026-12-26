#ifndef MANOTETE_ENGINE_ONLINE_DASHSCOPE_TYPES_H
#define MANOTETE_ENGINE_ONLINE_DASHSCOPE_TYPES_H

#include <string>
#include <string_view>

namespace manotete::engine::online {
/// One enrolled voice known to the voice customization service.
struct dashscope_voice_entry {
    std::string voice_id;
    std::string target_model;
    std::string status;
};

/// One speech synthesis request: whose key, which model and voice, the text,
/// and the two optional overrides. All six are plain strings handed in this
/// order, so a swapped pair is a well-formed request that synthesizes the wrong
/// utterance or speaks another character's line.
struct dashscope_speech {
    std::string api_key;
    std::string model;
    std::string text;
    std::string voice;
    std::string language_hint;
    std::string instruction;
};

/// What an enrollment writes into the voice list: the model the voice will
/// speak with, and the prefix that groups a character's voices.
struct voice_enrollment {
    std::string target_model;
    std::string prefix;
};

/// The stored key paired with the provider it belongs to. Bundling the two is
/// the point: a reversed pair resolves some other vendor's environment variable
/// and hands a live key to the wrong service rather than failing. Both members
/// are only ever compared and copied here, so a sliced view stays correct.
struct api_key_source {
    std::string_view provider;
    std::string_view key;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_DASHSCOPE_TYPES_H
