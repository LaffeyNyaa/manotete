#ifndef MANO_ENGINE_ONLINE_TOKENHUB_CLIENT_H
#define MANO_ENGINE_ONLINE_TOKENHUB_CLIENT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/term.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/translation.h"

/// Balanced translation model of the TokenHub service.
#define MANO_TOKENHUB_MT_PLUS_MODEL_ID "hy-mt3-plus"

/// Highest quality translation model of the TokenHub service.
#define MANO_TOKENHUB_MT_PRO_MODEL_ID "hy-mt3-pro"

/// Number of model ids in `mano_tokenhub_mt_model_ids`.
#define MANO_TOKENHUB_MT_MODEL_COUNT 3U

/// Translation model ids in dropdown order, the lightweight model first.
extern const char *const
    mano_tokenhub_mt_model_ids[MANO_TOKENHUB_MT_MODEL_COUNT];

/// Translation client of the TokenHub dedicated /v1/api/translations endpoint.
/// The handle is opaque and owns its HTTP transport; it is not shared between
/// threads.
typedef struct mano_tokenhub_client mano_tokenhub_client_t;

/// Creates a client.
/// @return The new handle, or NULL when it cannot be allocated.
mano_tokenhub_client_t *mano_tokenhub_client_create(void);

/// Releases `client`; NULL is a no-op.
void mano_tokenhub_client_destroy(mano_tokenhub_client_t *client);

/// Translates text with optional glossary terms; `*out_text` is replaced with
/// a new owned block on success and left untouched otherwise.
/// @param client Client to post through.
/// @param call Borrowed translation request.
/// @param terms Borrowed glossary terms; NULL with a zero count is allowed.
/// @param term_count Number of terms; at most the first ten are sent.
/// @param cancelled Polled during the transfer; may be NULL.
/// @param user Passed back unchanged to `cancelled`.
/// @param out_text Receives the translated text on success; the caller frees
/// the previous value and the new one.
/// @return True when the service returned non-empty translated text; false
/// when cancelled, on failure or on an allocation failure. Failures are
/// logged at warning level and never escape.
bool mano_tokenhub_client_translate(const mano_tokenhub_client_t *client,
                                    const mano_translation_call_t *call,
                                    const mano_glossary_term_t *terms,
                                    size_t term_count,
                                    mano_cancelled_fn_t cancelled, void *user,
                                    char **out_text);

#endif // MANO_ENGINE_ONLINE_TOKENHUB_CLIENT_H
