#ifndef MANO_TOOLS_FORMAT_STATUS_H
#define MANO_TOOLS_FORMAT_STATUS_H

/// The one shared error enum for the whole tools module.
typedef enum mano_status_t {
    MANO_OK = 0,
    MANO_ERROR_INVALID_ARGUMENT,
    MANO_ERROR_NOT_FOUND,
    MANO_ERROR_IO,
    MANO_ERROR_OUT_OF_MEMORY,
    MANO_ERROR_NOT_TEXT,
    MANO_ERROR_TOO_LARGE,
    MANO_ERROR_INVALID_UTF8,
    MANO_ERROR_JSON,
    MANO_ERROR_EXTERNAL
} mano_status_t;

#endif // MANO_TOOLS_FORMAT_STATUS_H
