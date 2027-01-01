#ifndef MANO_GAME_DATA_SCRIPT_PARSER_H
#define MANO_GAME_DATA_SCRIPT_PARSER_H

#include <stdbool.h>
#include <stddef.h>

typedef struct mano_store mano_store_t;

/// Reads one stored script into the library: its script.json, then the
/// snapshot sidecars, repairing the voice paths an older folder name left
/// behind.
/// @param data Store holding the in-memory library and its documents.
/// @param directory Folder the script document sits in.
/// @param directory_size Byte count of `directory`.
/// @param name Folder name of the script.
/// @param name_size Byte count of `name`.
/// @return True when the script joined the library.
bool mano_script_parser_parse_script(const mano_store_t *data,
                                     const char *directory,
                                     size_t directory_size, const char *name,
                                     size_t name_size);

#endif // MANO_GAME_DATA_SCRIPT_PARSER_H
