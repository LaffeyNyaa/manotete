#ifndef MANOTETE_GAME_DATA_MODEL_H
#define MANOTETE_GAME_DATA_MODEL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/game/data/script.h"
#include "manotete/game/data/tone.h"

namespace manotete::game::data {
class store;

inline constexpr std::size_t name_capacity = 64;

/// A stored entity's id is its display name, so both share one size.
inline constexpr std::size_t id_capacity = name_capacity;

inline constexpr std::size_t path_capacity = 512;
inline constexpr std::size_t term_capacity = 32;

/// Vertical distance in metres covered by one storey of a map.
inline constexpr float floor_height = 3.0F;

enum class gender_kind : std::uint8_t { Male, Female, Other };

/// Target language for speech synthesis of an utterance.
enum class tts_language : std::uint8_t {
    Original,
    Zh,
    En,
    De,
    It,
    Pt,
    Es,
    Ja,
    Ko,
    Fr,
    Ru,
    Count,
};

struct expression {
    std::string name;
    std::string sprite;

    /// Whether this sprite is a whole picture rather than a humanoid bust.
    bool non_humanoid = false;
};

/// A single translation term applied before speech synthesis.
struct term {
    std::string source;
    std::string target;
};

/// One canned utterance a player can send from the play screen: a short name
/// the menu lists, the speech content it sends, and an optional recorded voice
/// played instead of synthesized speech. The voice path is relative to the data
/// root like the character's own voice sample, so exporting the character
/// carries it.
struct preset {
    std::string name;
    std::string text;
    std::string voice;
};

/// The most presets one character may hold.
inline constexpr std::size_t max_presets = 16;

/// Preset names and speech content are measured in UTF-8 bytes.
inline constexpr std::size_t preset_name_capacity = 32;

inline constexpr std::size_t preset_text_capacity = 511;

struct character {
    std::string id;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    gender_kind gender = gender_kind::Female;

    /// Legacy character-level framing, kept only until the stages switch to the
    /// per-expression flag; `expression::non_humanoid` is authoritative.
    bool humanoid = true;

    tts_language speech_language = tts_language::Original;
    std::string voice;
    std::string fish_audio_voice;

    /// The persona text an online model reads when it plays this character.
    std::string persona;

    std::vector<expression> expressions;
    std::vector<term> terms;
    std::vector<preset> presets;

    expression &expression_add(const std::string &name,
                               const std::string &sprite);

    void expression_remove(std::size_t index);
    void expression_move(std::size_t from, std::size_t to);

    /// Adds an empty translation term; null when the limit is reached.
    term *term_add();

    void term_remove(std::size_t index);

    /// Adds an empty preset; null when the limit is reached.
    preset *preset_add();

    void preset_remove(std::size_t index);
};

/// An imported background music track.
struct music_track {
    std::string id;
    std::string name;
    std::string rel;
    float gain = 1.0F;
    bool global = false;
};

struct scene {
    std::string name;
    std::string image;
    std::array<float, 3> position{};
    float yaw = 0.0F;

    /// Whether voices spoken inside this scene carry a short indoor echo.
    bool indoor_echo = false;

    std::vector<int> adjacent;
    std::string music_id;

    void add_adjacent(std::size_t other);
    void remove_adjacent(std::size_t other);
    void move_adjacent(std::size_t from, std::size_t to);
    [[nodiscard]] bool is_adjacent(std::size_t other) const;
};

/// Where a new scene stands. A struct because four floats in a row compile in
/// any order.
struct scene_placement {
    std::array<float, 3> position{};
    float yaw = 0.0F;
};

/// The integer every stored or sent form — map JSON, recording definitions,
/// the room snapshot message — carries for a missing spawn scene; in memory
/// the model keeps an empty optional instead.
inline constexpr std::int32_t no_spawn_scene_value = -1;

struct map {
    std::string id;
    std::string name;
    std::string thumbnail;

    /// The scene a player enters at; empty when the map has no scene.
    std::optional<int> spawn_scene = 0;

    /// The world's standing setup the editor edits as free text; the bots'
    /// system prompts embed it like a persona.
    std::string background;

    std::vector<scene> scenes;
    std::vector<music_track> musics;

    int scene_add(const std::string &name, const scene_placement &placement);

    /// Removes a scene of the bare map only; `store::map_scene_remove` also
    /// keeps the scripts that bind their scenes to it in step.
    void scene_remove(std::size_t index);

    /// Links two scenes in both directions; ignored when already linked.
    void scene_add_adjacent(std::size_t scene_index, std::size_t other_index);

    /// Unlinks two scenes in both directions.
    void scene_remove_adjacent(std::size_t scene_index,
                               std::size_t other_index);

    void scene_move_adjacent(std::size_t scene_index, std::size_t from,
                             std::size_t to);

    [[nodiscard]] bool scene_is_adjacent(std::size_t scene_index,
                                         std::size_t other_index) const;

    /// Collects the distinct storeys, snapped to whole storeys.
    [[nodiscard]] std::vector<float> floors() const;

    /// Adds a track and returns its index; the caller assigns id/rel/name/gain.
    int music_add(const music_track &track);

    void music_remove(std::size_t index);

    /// Returns the index of a track id; empty when absent.
    [[nodiscard]] std::optional<std::size_t>
    music_index(const std::string &id) const;
};

/// Deletes an expression and its sprite file when no longer referenced.
bool expression_delete(store &owner, character &target, std::size_t index);

/// The speech synthesis code of a language, e.g. `zh`. The original language
/// carries an empty code, because its text keeps the language it was written
/// in.
std::string_view tts_code(tts_language lang);

/// Returns the speech synthesis language name for translation; nullopt when
/// the language has no name of its own, which is the case for the original
/// language, and when the language is outside the table.
std::optional<std::string_view> tts_name(tts_language lang);

/// Returns the localized display label of a speech synthesis language.
std::string_view tts_label(tts_language lang);

/// Writes the storey name for a vertical position, e.g. `1F` or `B2F`.
std::string floor_label(float y);

/// What one fixed-point decimal text renders: the value and how many
/// fraction digits it gets.
struct fixed_text_spec {
    double value = 0.0;
    std::size_t digits = 0;
};

/// Assembles a decimal fixed-point text of the spec's value with exactly its
/// fraction digits from scaled integers, keeping the whole binary float
/// formatter out of the shipped binary. The value must be a float widened to
/// double, so scaling stays exact, and ties round to even like std::format's
/// fixed presentation, so replacing a `{:.Nf}` placeholder changes no byte.
std::string fixed_text(fixed_text_spec spec);

/// Trims ASCII whitespace from both ends of a name.
std::string name_trim(std::string_view name);

/// Folds a name for uniqueness comparison: trimmed, with ASCII letters
/// lowercased.
std::string name_folded(std::string_view name);

/// Characters whose stored folder changed name while the library loaded, so
/// saved lobby choices can follow them. Each pair is old id then new id.
struct startup_renames {
    std::vector<std::pair<std::string, std::string>> characters;
};

/// One scene addressed through the store: which map, and which scene of it. A
/// struct because two indices in a row compile even when swapped.
struct map_scene_ref {
    std::size_t map = 0;
    std::size_t scene = 0;
};

/// Owns the characters, maps and scripts stored under the user directory.
class store {
  public:
    /// Loads the whole library; throws std::runtime_error on failure.
    explicit store(const std::string &user_dir);

    ~store();

    store(const store &) = delete;
    store &operator=(const store &) = delete;
    store(store &&) = delete;
    store &operator=(store &&) = delete;

    [[nodiscard]] const std::string &user_dir() const;

    /// The loaded characters, modifiable in place.
    std::vector<character> &characters();

    [[nodiscard]] const std::vector<character> &characters() const;

    /// The loaded maps, modifiable in place.
    std::vector<map> &maps();

    [[nodiscard]] const std::vector<map> &maps() const;

    /// The loaded scripts, modifiable in place.
    std::vector<script_document> &scripts();

    [[nodiscard]] const std::vector<script_document> &scripts() const;

    character &character_create();

    /// Writes the character next to its assets; false when the file cannot be
    /// written.
    [[nodiscard]] bool character_save(const character &character) const;

    /// Deletes the character and its folder; false when the folder cannot be
    /// removed, which keeps the character in the list.
    bool character_delete(std::size_t index);

    map &map_create();

    /// Writes the map next to its assets; false when the file cannot be
    /// written.
    [[nodiscard]] bool map_save(const map &map) const;

    /// Deletes the map and its folder, unbinding every script that used it;
    /// false when the folder cannot be removed.
    bool map_delete(std::size_t index);

    /// Removes a map scene and follows through to the scripts bound to that
    /// map: an entry pointing at the removed scene loses its binding and later
    /// scenes shift down. false when the map or a script cannot be written.
    bool map_scene_remove(const map_scene_ref &ref);

    /// Whether another character already carries this name; `except_id` names
    /// the character itself, which never counts against its own name.
    [[nodiscard]] bool
    character_name_taken(std::string_view name,
                         std::string_view except_id = {}) const;

    /// Whether another map already carries this name; `except_id` names the map
    /// itself, which never counts against its own name.
    [[nodiscard]] bool map_name_taken(std::string_view name,
                                      std::string_view except_id = {}) const;

    /// Reloads one character from disk, keeping its position when present.
    std::optional<std::size_t> character_reload(const std::string &id);

    /// Reloads one map from disk, keeping its position when present.
    std::optional<std::size_t> map_reload(const std::string &id);

    /// Creates a script whose id and folder use `name`, already validated and
    /// unique.
    script_document &script_create(const std::string &name);

    /// Writes the script next to its voices; false when the file cannot be
    /// written.
    [[nodiscard]] bool script_save(const script_document &script) const;

    /// Deletes the script and its folder; false when the folder cannot be
    /// removed, which keeps the script in the list.
    bool script_delete(std::size_t index);

    /// Character folders that the load renamed to their display names.
    [[nodiscard]] const startup_renames &load_renames() const;

    /// Resolves a relative asset path under the user directory.
    [[nodiscard]] std::string path(const std::string &relative) const;

    [[nodiscard]] std::string character_dir(const character &character) const;
    [[nodiscard]] std::string map_dir(const map &map) const;
    [[nodiscard]] std::string script_dir(const script_document &script) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MODEL_H
