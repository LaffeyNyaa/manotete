#ifndef MANO_ENGINE_CORE_STATUS_H
#define MANO_ENGINE_CORE_STATUS_H

/// Status returned by every fallible engine core function.
typedef enum mano_status {
    MANO_OK = 0,
    MANO_ERR_ALLOC,
    MANO_ERR_INVALID,
    MANO_ERR_NOT_FOUND,
    MANO_ERR_IO,
    MANO_ERR_PARSE,
    MANO_ERR_RANGE,
    MANO_ERR_STATE,
    MANO_ERR_UNSUPPORTED
} mano_status_t;

#endif // MANO_ENGINE_CORE_STATUS_H
