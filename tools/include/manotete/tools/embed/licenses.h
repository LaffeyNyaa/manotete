#ifndef MANO_TOOLS_EMBED_LICENSES_H
#define MANO_TOOLS_EMBED_LICENSES_H

/// The About-documents embedder: folds CRLF line endings, concatenates the
/// license texts and packs them into one compressed blob.

/// Entry point of the mano_embed_licenses tool.
/// argv: <program> <output.h> <output.c> <source>...
/// Returns the process exit code.
int mano_embed_licenses_main(int argc, char **argv);

#endif // MANO_TOOLS_EMBED_LICENSES_H
