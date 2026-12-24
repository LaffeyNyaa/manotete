#ifndef MANOTETE_GAME_DATA_MODEL_COMMON_H
#define MANOTETE_GAME_DATA_MODEL_COMMON_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace manotete::game::data {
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

inline constexpr std::size_t max_presets = 16;

/// Preset names and speech content are measured in UTF-8 bytes.
inline constexpr std::size_t preset_name_capacity = 32;

inline constexpr std::size_t preset_text_capacity = 511;

struct music_track {
    std::string id;
    std::string name;
    std::string rel;
    float gain = 1.0F;
    bool global = false;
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

/// What one fixed-point decimal text renders: the value and how many
/// fraction digits it gets.
struct fixed_text_spec {
    double value = 0.0;
    std::size_t digits = 0;
};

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

/// Assembles a decimal fixed-point text of the spec's value with exactly its
/// fraction digits from scaled integers, keeping the whole binary float
/// formatter out of the shipped binary. The value must be a float widened to
/// double, so scaling stays exact, and ties round to even like std::format's
/// fixed presentation, so replacing a `{:.Nf}` placeholder changes no byte.
/// @throws std::bad_alloc when formatting the fixed text allocates.
std::string fixed_text(fixed_text_spec spec);

/// Trims ASCII whitespace from both ends of a name.
std::string name_trim(std::string_view name);

/// Folds a name for uniqueness comparison: trimmed, with ASCII letters
/// lowercased.
std::string name_folded(std::string_view name);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MODEL_COMMON_H
