#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "mano/game/data/tone.h"

namespace mano::game::data {

class store;

/** Speaking characters one dialogue can hold. */
inline constexpr std::size_t script_actor_limit = 3;

/** One character standing on stage during an utterance. */
struct script_actor {
    std::string character_id;
    std::string expression;
    int position = 0;
};

/** One spoken line. The target language comes from the speaking character and
    the delivery tone is chosen for the line itself. */
struct script_line {
    std::string text;

    /** Character id whose name the dialogue box shows; empty hides the name and
        leaves voice selection to the first standing actor. */
    std::string speaker;

    std::string spoken_text;
    std::string voice;
    bool voice_ready = false;
    data::tts_tone tone = data::tts_tone::Default;

    /** Music track id from the bound map; empty means no music. */
    std::string music_id;

    std::vector<script_actor> actors;
};

/** A scene entry that points at one scene of the bound map. */
struct script_scene_entry {
    std::string name;
    int map_scene = -1;
    std::vector<script_line> lines;
};

/** A self-contained script made of ordered scenes and their lines. */
struct script_document {
    std::string id;
    std::string name;
    std::string map_id;
    std::vector<script_scene_entry> scenes;

    /** Adds a scene bound to a map scene index; returns its index. */
    int scene_add(std::string scene_name, int map_scene);

    void scene_remove(std::size_t index);

    void scene_move(std::size_t from, std::size_t to);

    /** Adds a line to a scene; returns its index, or -1 for an invalid scene.
     */
    int line_add(std::size_t scene_index, std::string text);

    void line_remove(std::size_t scene_index, std::size_t line_index);

    void line_move(std::size_t scene_index, std::size_t from, std::size_t to);
};

/** Stable voice file name for one line of one scene. */
std::string script_voice_name(std::size_t scene_index, std::size_t line_index);

/** Default name for the scene about to be added, numbered from the script's
    current scene count so repeated additions stay distinct. */
std::string script_scene_name(const script_document &script);

/** Removes surrounding ASCII whitespace before a script name is saved. */
std::string script_name_trim(std::string_view name);

/** Whether a non-empty name is unique after trimming and ASCII case folding;
    `skip_index` excludes the script currently being renamed. */
bool script_name_available(const store &data, std::string_view name,
                           std::size_t skip_index = SIZE_MAX);

/** Collects every asset path a script refers to, relative to the user dir. */
std::vector<std::string> script_assets(const script_document &script,
                                       const store &data);

} // namespace mano::game::data
