#ifndef MANOTETE_GAME_RECORDING_PACKAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_RECORDING_PACKAGE_INTERNAL_TYPES_H

#include <cstdint>
#include <string>

namespace manotete::game::recording {
/// How far unpacking an archive's entries got before it stopped.
enum class extract_status : std::uint8_t { Ok = 0, Invalid, Failed };

/// The recording name an import archive's manifest carries, and why reading
/// the archive failed when it did.
struct entry_result {
    std::string recording;
    std::string error;
};

/// The directory an import filled, and why extracting the archive failed when
/// it did.
struct extract_result {
    std::string target;
    std::string error;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PACKAGE_INTERNAL_TYPES_H
