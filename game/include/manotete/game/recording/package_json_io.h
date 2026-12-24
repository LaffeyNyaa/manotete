#ifndef MANOTETE_GAME_RECORDING_PACKAGE_JSON_IO_H
#define MANOTETE_GAME_RECORDING_PACKAGE_JSON_IO_H

#include <memory>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace manotete::game::recording {
/// Shared JSON I/O for package definition and manifest files; every failure
/// fills `error` with the localized package error key for the failing stage.
class package_json_io {
  public:
    package_json_io();
    package_json_io(const package_json_io &) = delete;
    package_json_io &operator=(const package_json_io &) = delete;
    package_json_io(package_json_io &&) = delete;
    package_json_io &operator=(package_json_io &&) = delete;
    ~package_json_io();

    bool read_json(const std::string &directory, std::string_view name,
                   nlohmann::ordered_json &out, std::string *error);

    bool write_json(const std::string &directory, std::string_view name,
                    const nlohmann::ordered_json &root, std::string *error);

    bool ensure_directory(const std::string &directory, std::string *error);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PACKAGE_JSON_IO_H
