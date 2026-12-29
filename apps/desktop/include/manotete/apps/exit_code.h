#ifndef MANO_APPS_EXIT_CODE_H
#define MANO_APPS_EXIT_CODE_H

/// The codes a launch reports: a launch that never started and one that was
/// interrupted keep their own code, so a supervisor can tell either from a
/// plain success or failure.
typedef enum mano_exit_code {
    MANO_EXIT_CODE_COMPLETED = 0,
    MANO_EXIT_CODE_FAILED = 1,
    MANO_EXIT_CODE_INTERRUPTED = 2,
    MANO_EXIT_CODE_NOT_STARTED = 3
} mano_exit_code_t;

#endif // MANO_APPS_EXIT_CODE_H
