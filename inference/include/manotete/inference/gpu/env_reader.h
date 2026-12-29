#ifndef MANO_INFERENCE_GPU_ENV_READER_H
#define MANO_INFERENCE_GPU_ENV_READER_H

/// Serialises environment lookups inside the inference dll and copies values
/// before returning them so no pointer into the environment block escapes.
typedef struct mano_infer_env_reader mano_infer_env_reader_t;

/// @return The process-wide reader, created on first use.
mano_infer_env_reader_t *mano_infer_env_reader_instance(void);

/// @param reader Process-wide reader.
/// @param name NUL-terminated environment variable name.
/// @return An owned NUL-terminated value the caller releases with `free`, or
/// NULL when the variable is absent or cannot be copied.
char *mano_infer_env_reader_read(mano_infer_env_reader_t *reader,
                                 const char *name);

#endif // MANO_INFERENCE_GPU_ENV_READER_H
