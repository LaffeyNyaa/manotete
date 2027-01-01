#ifndef MANO_APPS_COMMAND_LINE_PARSER_H
#define MANO_APPS_COMMAND_LINE_PARSER_H

#include "manotete/engine/core/status.h"

#include "manotete/apps/command_line.h"

/// Interprets the launch arguments, logging each refusal before returning an
/// error so a mistyped launch exits instead of opening a window.
typedef struct mano_command_line_parser mano_command_line_parser_t;

/// Creates the parser; release it with `mano_command_line_parser_destroy`.
/// @return The new handle, or NULL on allocation failure.
mano_command_line_parser_t *mano_command_line_parser_create(void);

/// Releases `parser`; NULL is a no-op.
void mano_command_line_parser_destroy(mano_command_line_parser_t *parser);

/// Parses `argv` starting after the program name; conflicting or unknown
/// options are logged here.
/// @param argc Argument count including the program name.
/// @param argv Argument vector including the program name.
/// @param out Receives the owned request only on success; the caller releases
///            its `argument` with `mano_command_line_clear`.
/// @return OK when accepted, ERR_PARSE when the arguments were refused,
///         ERR_INVALID for a NULL argument, or ERR_ALLOC.
mano_status_t mano_command_line_parser_parse(mano_command_line_parser_t *parser,
                                             int argc, char *const argv[],
                                             mano_command_line_t *out);

#endif // MANO_APPS_COMMAND_LINE_PARSER_H
