#ifndef MANO_ENGINE_I18N_LOCALE_H
#define MANO_ENGINE_I18N_LOCALE_H

#include <stdarg.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale_types.h"

/// The active language, the inflated text tables of every embedded language and
/// the localized names of the selectable languages. The handle is opaque; the
/// arena, the tables, the key index and the language options are owned by the
/// instance. Every text it answers with is borrowed from that storage and stays
/// valid until the locale is destroyed.
typedef struct mano_locale mano_locale_t;

/// Creates a locale already set to the default embedded language.
/// @return The new handle, or NULL when the text arena, the key index or the
/// language options cannot be built.
mano_locale_t *mano_locale_create(void);

/// Releases `locale` and every text it handed out; NULL is a no-op.
void mano_locale_destroy(mano_locale_t *locale);

/// @return The process-wide locale, created and registered as the log sink's
/// localizer on first use, or NULL when it cannot be created.
mano_locale_t *mano_locale_instance(void);

/// Looks up the NUL-terminated `key` in the process-wide locale.
/// @return The borrowed localized text, or NULL when the key is unknown or the
/// process-wide locale is unavailable.
const char *mano_locale_instance_tr(const char *key);

/// Detects the language preferred by the system.
/// @param locale Unused, because detection reads only the embedded table; may
/// be NULL.
/// @return OK and the detected code, which the caller frees, holding the
/// default language when the system reports none this build provides; or
/// ERR_ALLOC.
mano_text_result_t mano_locale_detect(const mano_locale_t *locale);

/// Selects the language every lookup answers in. The code matches
/// case-insensitively, first as a whole and then by its primary subtag, so
/// `zh-CN` selects `zh`; a code no embedded language matches selects the
/// default language.
/// @return OK, or ERR_INVALID for a NULL `locale`, a NULL `code` or an empty
/// code.
mano_status_t mano_locale_set_language(mano_locale_t *locale, const char *code,
                                       size_t code_size);

/// @return The NUL-terminated code of the active language, borrowed from the
/// embedded table, or NULL for a NULL `locale`.
const char *mano_locale_language(const mano_locale_t *locale);

/// @return The NUL-terminated text of `key` in the active language, borrowed
/// from the locale, or NULL when no embedded entry names it or the text tables
/// could not be built.
const char *mano_locale_tr(const mano_locale_t *locale, const char *key,
                           size_t key_size);

/// Expands `text` by replacing every `{KEY}` placeholder with the text of
/// `KEY`. A placeholder that names no entry stays verbatim, and so does the
/// rest of the text after an unterminated `{`. A NULL `locale` leaves every
/// placeholder verbatim.
/// @return OK and the expanded text, which the caller frees; ERR_INVALID for a
/// NULL `text` with a non-zero `size`, or ERR_ALLOC.
mano_text_result_t mano_locale_localize(const mano_locale_t *locale,
                                        const char *text, size_t size);

/// @return The number of selectable languages, or 0 for a NULL `locale`.
size_t mano_locale_language_count(const mano_locale_t *locale);

/// Reads the selectable language at `index`, in the embedded order and named in
/// the active language.
/// @return The option, or NULL for a NULL `locale` or an out-of-range `index`.
/// The option and its texts are borrowed from the locale.
const mano_language_option_t *
mano_locale_language_at(const mano_locale_t *locale, size_t index);

/// Collects every code point the text tables of all embedded languages use.
/// @return OK and the code points in ascending order without duplicates, which
/// the caller frees; ERR_ALLOC when they cannot be collected.
mano_codepoints_result_t mano_locale_codepoints(const mano_locale_t *locale);

/// Collects every code point of `text`.
/// @return OK and the code points in ascending order without duplicates, which
/// the caller frees; ERR_INVALID for a NULL `text` with a non-zero `size`, or
/// ERR_ALLOC.
mano_codepoints_result_t mano_locale_codepoints_of(const char *text,
                                                   size_t size);

/// Renders the localized template named by `template_key` with the `printf`
/// arguments that follow, following the conventions of
/// `mano_format_render`. A localized text that fails to format
/// is written out unchanged instead, so a broken template degrades to its own
/// text rather than to an error.
/// @return OK and the rendered text, which the caller frees; ERR_ALLOC when it
/// cannot be allocated.
mano_text_result_t mano_locale_format(const mano_locale_t *locale,
                                      const char *template_key, ...);

/// The `va_list` form of `mano_locale_format`.
mano_text_result_t mano_locale_format_va(const mano_locale_t *locale,
                                         const char *template_key,
                                         va_list args);

/// Translates a log body key for the log sink.
/// @param key The key the log call site names.
/// @param context The `mano_locale_t` the callback was registered
/// with; a NULL context leaves `key` untranslated by answering NULL.
/// @return The borrowed, NUL-terminated text of `key`, or NULL when it is
/// unknown.
const char *mano_locale_log_translate(const char *key, size_t key_size,
                                      void *context);

#endif // MANO_ENGINE_I18N_LOCALE_H
