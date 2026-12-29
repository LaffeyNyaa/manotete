#ifndef MANO_GAME_CORE_BYTE_CAST_H
#define MANO_GAME_CORE_BYTE_CAST_H

/// Views a borrowed byte block as characters for a byte-oriented API that
/// takes `const char *`; C converts `void *` to an object pointer implicitly,
/// so no reinterpretation is needed at the call site.
/// @param data Borrowed bytes; may be NULL only with a zero size.
/// @return The same address typed as characters.
const char *mano_core_byte_as_chars(const void *data);

/// The writable counterpart for an API that fills a `char *` buffer.
/// @param data Writable bytes; may be NULL only with a zero capacity.
/// @return The same address typed as characters.
char *mano_core_byte_as_mutable_chars(void *data);

#endif // MANO_GAME_CORE_BYTE_CAST_H
