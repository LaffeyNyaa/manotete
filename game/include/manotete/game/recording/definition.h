#ifndef MANOTETE_GAME_RECORDING_DEFINITION_H
#define MANOTETE_GAME_RECORDING_DEFINITION_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "manotete/game/play/room.h"

namespace manotete::game::recording {
/// One scene of a recorded map; every asset path is relative to the
/// recording's assets directory.
struct scene_definition {
    std::string name;
    std::string image;
    std::array<float, 3> position{};
    float yaw = 0.0F;
    bool indoor_echo = false;
    std::vector<int> adjacent;
    std::string music_id;
};

struct music_definition {
    std::string id;
    std::string name;
    std::string rel;
    float gain = 1.0F;
    bool global = false;
};

/// The map a recording was played on, with asset paths relative to the
/// recording's assets directory.
struct map_definition {
    std::string id;
    std::string name;
    std::string thumbnail;
    std::optional<int> spawn_scene = 0;
    std::vector<scene_definition> scenes;
    std::vector<music_definition> musics;
};

/// One character seen during a recording. Expression sprites are relative to
/// the recording's assets directory, and each expression carries its own
/// framing. `humanoid` is the character-level legacy framing a package wrote
/// before the flag moved per expression: it is still read so an old package
/// replays as it recorded, and it serves as the fallback for an expression that
/// names none.
struct character_definition {
    std::string id;
    std::string name;
    std::array<std::uint8_t, 3> color{};

    bool humanoid = true;

    std::vector<play::expression> expressions;
};

/// Reads and writes the definition files of a recording package.
class definition {
  public:
    /// Resolves a path relative to the recording's assets directory.
    static std::string asset_path(const std::string &directory,
                                  const std::string &rel);

    static std::string voice_path(const std::string &directory,
                                  const std::string &rel);

    static bool read_map_definition(const std::string &directory,
                                    map_definition &out, std::string &error);

    static bool write_map_definition(const std::string &directory,
                                     const map_definition &value,
                                     std::string &error);

    /// Appends one character definition to the recording's definition log; a
    /// failed append leaves the log unchanged.
    static bool append_character_definition(const std::string &directory,
                                            const character_definition &value,
                                            std::string &error);

    static bool
    read_character_definitions(const std::string &directory,
                               std::vector<character_definition> &out,
                               std::string &error);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_DEFINITION_H
