#ifndef MANOTETE_GAME_RECORDING_DEFINITION_CODEC_H
#define MANOTETE_GAME_RECORDING_DEFINITION_CODEC_H

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/recording/definition.h"

namespace manotete::game::recording::detail {
/// Converts one map or character definition from the JSON stored inside a
/// recording package, and back, so a package is read and written in exactly one
/// place.
class definition_codec {
  public:
    using json = nlohmann::ordered_json;

    /// -1 is the contract value for "no spawn scene" in the package JSON on
    /// disk; in memory the field is an empty optional.
    static constexpr std::int32_t no_spawn_scene_json = -1;

    /// @param value Borrowed JSON object of one scene.
    /// @param out Filled with the decoded scene only when this returns true.
    /// @return True when the object held a valid scene.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool scene_from_json(const json &value, scene_definition &out);

    /// @param value Borrowed JSON object of one music track.
    /// @param out Filled with the decoded track only when this returns true.
    /// @return True when the object held a valid music track.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool music_from_json(const json &value, music_definition &out);

    /// @param line Borrowed text of one character line.
    /// @param out Filled with the decoded character only when this returns
    /// true.
    /// @return True when the line held a valid character record.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool character_from_line(std::string_view line,
                                    character_definition &out);

    /// @param value Definition to encode.
    /// @return JSON object written for that scene.
    /// @throws std::bad_alloc when allocating state or buffers.
    static json scene_to_json(const scene_definition &value);

    /// @param value Track to encode.
    /// @return JSON object written for that track.
    /// @throws std::bad_alloc when allocating state or buffers.
    static json music_to_json(const music_definition &value);

    /// Reads one JSON array of definitions, leaving `out` untouched when the
    /// key is absent and failing on any element the parser rejects.
    /// @param root Borrowed JSON object holding the array.
    /// @param key Borrowed name of the array field.
    /// @param out Caller-owned result replaced on success.
    /// @param parse Callable decoding one element into a definition.
    /// @return Computed count or index.
    /// @throws std::bad_alloc when allocating state or buffers.
    template <typename definition, typename parse_fn>
    static bool read_definition_list(const json &root, std::string_view key,
                                     std::vector<definition> &out,
                                     parse_fn parse) {
        const auto items = root.find(key);

        if (items == root.end()) {
            return true;
        }

        if (!items->is_array()) {
            return false;
        }

        out.reserve(items->size());

        for (const json &item : *items) {
            definition value;

            if (!parse(item, value)) {
                return false;
            }

            out.push_back(std::move(value));
        }

        return true;
    }
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_DEFINITION_CODEC_H
