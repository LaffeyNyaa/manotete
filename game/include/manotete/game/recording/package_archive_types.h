#ifndef MANO_GAME_RECORDING_PACKAGE_ARCHIVE_TYPES_H
#define MANO_GAME_RECORDING_PACKAGE_ARCHIVE_TYPES_H

/// The recording name an import archive's manifest carries, and why reading
/// the archive failed when it did. Both texts are owned; caller frees.
typedef struct mano_package_entry_result {
    char *recording;
    char *error;
} mano_package_entry_result_t;

/// The directory an import filled, and why extracting the archive failed.
/// Both texts are owned; caller frees.
typedef struct mano_package_extract_result {
    char *target;
    char *error;
} mano_package_extract_result_t;

#endif // MANO_GAME_RECORDING_PACKAGE_ARCHIVE_TYPES_H
