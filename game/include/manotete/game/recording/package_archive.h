#ifndef MANOTETE_GAME_RECORDING_PACKAGE_ARCHIVE_H
#define MANOTETE_GAME_RECORDING_PACKAGE_ARCHIVE_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/platform/archive.h"

namespace manotete::game::recording {
class temp_file;

/// Turns one recording directory into a self-contained archive and back: the
/// entry list an export writes, the name checks an import applies to what it
/// reads, and the extraction of every entry into a staging directory it only
/// hands over once the whole archive unpacked.
class package_archive {
  public:
    using entry = engine::platform::archive::entry;

    /// How far unpacking an archive's entries got before it stopped.
    enum class extract_status : std::uint8_t { Ok = 0, Invalid, Failed };

    /// The recording name an import archive's manifest carries, and why reading
    /// the archive failed when it did.
    struct entry_result {
        std::string recording;
        std::string error;
    };

    /// The directory an import filled, and why extracting the archive failed
    /// when it did.
    struct extract_result {
        std::string target;
        std::string error;
    };

    /// A fresh path under the preferences directory that a staged file may
    /// take.
    /// @param prefix Leading text of the generated file name.
    /// @throws std::bad_alloc when building the path allocates.
    static std::string temporary_path(std::string_view prefix);

    /// Reads one file into the entry list under `name`; false when it cannot be
    /// read.
    /// @throws std::bad_alloc when growing the entry list allocates.
    static bool add_file_entry(std::vector<entry> &entries,
                               const std::string &name,
                               const std::filesystem::path &path);

    /// Reads the recording name out of an import manifest; false when the text
    /// is not a manifest this build understands.
    static bool parse_import_manifest(const std::string &text,
                                      std::string &name);

    /// Reads every entry of an import archive and the recording name its
    /// manifest carries, staging a content URI under `temporary` first.
    /// @throws std::bad_alloc when reading the archive allocates.
    static bool read_import_entries(const std::string &source,
                                    temp_file &temporary,
                                    std::vector<entry> &entries,
                                    entry_result &result);

    /// Extracts an archive into a fresh, uniquely named directory under `root`
    /// and moves it into place only after every entry unpacked.
    /// @throws std::bad_alloc when staging the extraction allocates.
    static bool extract_import(const std::string &root,
                               const std::string &recording,
                               const std::vector<entry> &entries,
                               extract_result &result);

  private:
    /// @throws std::bad_alloc when opening or growing the file allocates.
    static bool extract_file(const entry &item, const std::string &target);

    /// @throws std::bad_alloc when creating a directory or reading allocates.
    static extract_status extract_entries(const std::vector<entry> &entries,
                                          const std::string &directory,
                                          bool &manifest_seen);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PACKAGE_ARCHIVE_H
