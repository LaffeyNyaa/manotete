#ifndef MANOTETE_GAME_DATA_SCRIPT_H
#define MANOTETE_GAME_DATA_SCRIPT_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/tone.h"

namespace manotete::game::data {
class store;
struct map;

/// The character and map state a script captured when it last saved. A
/// receiving device plays the script from this snapshot even without the
/// matching library entries, and a library edit never removes what the
/// snapshot already holds.
struct script_snapshot {
    /// The captured speaking characters, keyed by the library ids they were
    /// mirrored from.
    std::vector<character> characters;

    /// The captured bound map; empty while the script binds no map or none
    /// could be captured.
    std::optional<map> bound_map;
};

/// Speaking characters one dialogue can hold.
inline constexpr std::size_t script_actor_limit = 3;

/// The integer script JSON stores for a scene entry bound to no map scene;
/// in memory the entry keeps an empty optional instead.
inline constexpr int no_map_scene_value = -1;

struct script_actor {
    std::string character_id;
    std::string expression;
    int position = 0;
};

/// One spoken line. The target language comes from the speaking character and
/// the delivery tone is chosen for the line itself.
struct script_line {
    std::string text;

    /// Character id whose name the dialogue box shows; empty hides the name and
    /// leaves voice selection to the first standing actor.
    std::string speaker;

    std::string spoken_text;
    std::string voice;
    bool voice_ready = false;
    data::tts_tone tone = data::tts_tone::Default;

    /// Music track id from the bound map; empty means no music.
    std::string music_id;

    std::vector<script_actor> actors;
};

struct script_scene_entry {
    std::string name;

    /// The bound map scene; empty while the entry binds no map scene.
    std::optional<int> map_scene;

    /// The bound scene's indoor echo captured when this entry was bound or the
    /// scene's echo switch changed. Playback reads only this snapshot.
    bool indoor_echo = false;

    std::vector<script_line> lines;
};

/// The authoritative indoor echo for one script scene entry: only its stored
/// snapshot counts, and an unbound entry never echoes.
bool script_scene_echo(const script_scene_entry &entry);

/// The indoor echo of a bound map scene, used to capture a script's snapshot.
bool map_scene_echo(const map *bound_map, std::optional<int> map_scene);

/// One line addressed through its scene. A struct because two indices in a
/// row compile even when the caller swaps them.
struct line_ref {
    std::size_t scene = 0;
    std::size_t line = 0;
};

struct script_document {
    std::string id;
    std::string name;
    std::string map_id;
    std::vector<script_scene_entry> scenes;

    /// The snapshot the script resolves its cast and bound map from before
    /// falling back to the library; synced on save, never cleared by one.
    script_snapshot snapshot;

    /// Adds a scene bound to a map scene index; an empty index leaves the
    /// entry unbound. Returns the new entry's index.
    int scene_add(std::string scene_name, std::optional<int> map_scene);

    void scene_remove(std::size_t index);

    void scene_move(std::size_t from, std::size_t to);

    /// Adds a line to a scene; returns its index, or empty for an invalid
    /// scene.
    std::optional<int> line_add(std::size_t scene_index, std::string text);

    void line_remove(const line_ref &line);

    void line_move(const line_ref &from, std::size_t to);
};

/// Stable voice file name for one line of one scene.
std::string script_voice_name(std::size_t scene_index, std::size_t line_index);

/// Default name for the scene about to be added, numbered from the script's
/// current scene count so repeated additions stay distinct.
std::string script_scene_name(const script_document &script);

/// Whether a non-empty name is unique after trimming and ASCII case folding;
/// `skip_index` excludes the script currently being renamed.
/// @throws std::bad_alloc when folding stored names allocates.
bool script_name_available(const store &data, std::string_view name,
                           std::optional<std::size_t> skip_index = {});

/// Collects every asset path a script refers to, relative to the user dir.
std::vector<std::string> script_assets(const script_document &script,
                                       const store &data);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_SCRIPT_H
