#ifndef MANO_TOOLS_FORMAT_TARGETS_H
#define MANO_TOOLS_FORMAT_TARGETS_H

#include "manotete/tools/format/status.h"
#include "manotete/tools/format/targets_types.h"

/// Walk ``root`` once and split the format targets into their groups; the text
/// files and every group list end up sorted by path. Owned by the caller.
mano_status_t mano_targets_collect(const char *root, mano_targets_t *targets);

void mano_targets_release(mano_targets_t *targets);

#endif // MANO_TOOLS_FORMAT_TARGETS_H
