#ifndef MANOTETE_ENGINE_ONLINE_TRANSLATION_H
#define MANOTETE_ENGINE_ONLINE_TRANSLATION_H

#include <string>

namespace manotete::engine::online {
/** What a translation provider is asked to do, before the glossary and the
    cancellation probe: whose key, which model, the text and its target
    language. The four are plain strings that every provider takes in this
    order, so a swapped pair still builds a valid request and silently
    translates the API key or sends the text to another language. Kept by value
    because a caller may assemble it from settings it then drops. */
struct translation_call {
    std::string api_key;
    std::string model;
    std::string text;
    std::string target_language;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_TRANSLATION_H
