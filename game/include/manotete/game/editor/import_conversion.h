#ifndef MANO_GAME_EDITOR_IMPORT_CONVERSION_H
#define MANO_GAME_EDITOR_IMPORT_CONVERSION_H

#include "manotete/game/editor/editor_types.h"

/// Turns the file a job picked into the asset its target names: an image is
/// decoded, scaled and re-encoded as WebP, a voice or music file is decoded,
/// loudness-normalized and re-encoded as OGG, and every outcome is recorded in
/// the job.
/// @param job In-flight job carrying the source, the target and the kind.
void mano_import_conversion_run(mano_import_job_t *job);

#endif // MANO_GAME_EDITOR_IMPORT_CONVERSION_H
