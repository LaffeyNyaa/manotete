#ifndef MANO_ENGINE_CORE_TERM_H
#define MANO_ENGINE_CORE_TERM_H

#include <stddef.h>

/// One glossary term loaded from the translation dictionary: the word the story
/// text marked, and the word the reader sees in its place. Both texts are
/// borrowed from the document the term was loaded from, so a term neither
/// copies nor owns text and lives only as long as that document.
typedef struct mano_glossary_term {
    const char *source;
    size_t source_size;
    const char *target;
    size_t target_size;
} mano_glossary_term_t;

#endif // MANO_ENGINE_CORE_TERM_H
