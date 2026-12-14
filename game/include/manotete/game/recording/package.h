#ifndef MANOTETE_GAME_RECORDING_PACKAGE_H
#define MANOTETE_GAME_RECORDING_PACKAGE_H

#include <string>

namespace manotete::game::recording {
/** Writes one recording directory into a single self-contained archive. The
    output may be a content URI. */
bool export_archive(const std::string &directory, const std::string &output,
                    std::string &error);

/** Unpacks one archive into the recordings root under a fresh, unique name.
    The input may be a content URI. */
bool import_archive(const std::string &source, const std::string &root,
                    std::string &imported_directory, std::string &error);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PACKAGE_H
