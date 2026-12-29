#ifndef MANO_ENGINE_ONLINE_TRANSLATION_H
#define MANO_ENGINE_ONLINE_TRANSLATION_H

#include <stddef.h>

/// What a translation provider is asked to do, before the glossary and the
/// cancellation probe: whose key, which model, the text and its target
/// language. The four texts are handed in this order, so a swapped pair still
/// builds a valid request and silently translates the API key or sends the text
/// to another language. Every text is borrowed and must stay valid for the
/// duration of the call.
typedef struct mano_translation_call {
    const char *api_key;
    size_t api_key_size;
    const char *model;
    size_t model_size;
    const char *text;
    size_t text_size;
    const char *target_language;
    size_t target_language_size;
} mano_translation_call_t;

#endif // MANO_ENGINE_ONLINE_TRANSLATION_H
