#ifndef MANO_TOOLS_RUN_H
#define MANO_TOOLS_RUN_H

#include "manotete/tools/status.h"

/// Run the whole format flow against the current working directory.
/// Returns ``MANO_OK`` when no file failed, anything otherwise.
mano_status_t mano_run_format(void);

#endif // MANO_TOOLS_RUN_H
