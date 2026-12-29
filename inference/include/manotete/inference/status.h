#ifndef MANO_INFERENCE_STATUS_H
#define MANO_INFERENCE_STATUS_H

/// Status returned by every fallible inference function. The module is a
/// standalone library that the engine loads by hand, so it carries its own
/// enumeration instead of reaching into the engine: the members and their
/// order match the engine's, with cancellation appended because a load the
/// player abandoned is not a failure of the module.
typedef enum mano_status {
    MANO_OK = 0,
    MANO_ERR_ALLOC,
    MANO_ERR_INVALID,
    MANO_ERR_NOT_FOUND,
    MANO_ERR_IO,
    MANO_ERR_PARSE,
    MANO_ERR_RANGE,
    MANO_ERR_STATE,
    MANO_ERR_UNSUPPORTED,
    MANO_ERR_CANCELLED
} mano_status_t;

#endif // MANO_INFERENCE_STATUS_H
