#ifndef MANO_APPS_APPLICATION_H
#define MANO_APPS_APPLICATION_H

/// Owns the whole launch sequence so startup, console setup, dispatch and
/// shutdown stay in one place regardless of the selected run mode.
typedef struct mano_application mano_application_t;

/// Creates the application; release it with `mano_application_destroy`.
/// @return The new handle, or NULL on allocation failure.
mano_application_t *mano_application_create(void);

/// Releases `application`; NULL is a no-op.
void mano_application_destroy(mano_application_t *application);

/// Runs the launch described by `argv`, logging failures and converting them
/// into a process exit code.
/// @param argc Argument count including the program name.
/// @param argv Argument vector including the program name.
/// @return One of `mano_exit_code_t`.
int mano_application_run(mano_application_t *application, int argc,
                         char *const argv[]);

#endif // MANO_APPS_APPLICATION_H
