#ifndef MANO_TOOLS_EMBED_LOCALES_H
#define MANO_TOOLS_EMBED_LOCALES_H

/// The locale-table embedder: turns the JSON files under assets/locales/
/// into one compressed text arena plus a generated header of key constants.

/// Entry point of the mano_embed_locales tool.
/// argv: <program> <output.h> <output.c> <prefix> <default-code> <source>...
/// Returns the process exit code.
int mano_embed_locales_main(int argc, char **argv);

#endif // MANO_TOOLS_EMBED_LOCALES_H
