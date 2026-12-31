#ifndef MANO_TOOLS_FORMAT_PROCESS_H
#define MANO_TOOLS_FORMAT_PROCESS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/tools/format/status.h"

/// The outcome of one external tool invocation; ``output`` combines stdout and
/// stderr, is owned by the caller and is NULL when the output was not captured.
typedef struct mano_process_result_t {
    mano_status_t status;
    int exit_code;
    char *output;
} mano_process_result_t;

/// Return the full path of ``tool`` found on PATH; owned by the caller.
/// Returns ``MANO_ERROR_NOT_FOUND`` when the tool is not on PATH.
mano_status_t mano_process_resolve(const char *tool, char **out_path);

/// Run ``argv`` (``argv[0]`` is a resolved executable path) in ``cwd`` with its
/// output redirected to a scratch sink; ``output`` is filled only when
/// ``capture``.
mano_status_t mano_process_run(const char *const *argv, size_t argc,
                               const char *cwd, bool capture,
                               mano_process_result_t *result);

#endif // MANO_TOOLS_FORMAT_PROCESS_H
