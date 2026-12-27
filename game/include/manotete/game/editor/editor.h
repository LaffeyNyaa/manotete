#ifndef MANOTETE_GAME_EDITOR_EDITOR_H
#define MANOTETE_GAME_EDITOR_EDITOR_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/core/game.h"

namespace manotete::game::editor {
inline constexpr float map_scale = 80.0F;
inline constexpr float map_top = 58.0F;
inline constexpr float zoom_min = 0.4F;
inline constexpr float zoom_max = 3.0F;
inline constexpr float zoom_step = 1.12F;
inline constexpr float zoom_ease_rate = 14.0F;
inline constexpr float scene_card_width = 160.0F;
inline constexpr float scene_card_height = 96.0F;

/// Card label metrics at zoom 1 in dp: layout is baked at zoom_max and the
/// canvas scales down, keeping labels crisp on downscale.
inline constexpr float card_label_size = 18.0F;

inline constexpr float card_label_bar = 28.0F;
inline constexpr float card_yaw_chip = 18.0F;
inline constexpr float card_yaw_glyph = 12.0F;
inline constexpr float card_yaw_top = 4.0F;
inline constexpr float card_yaw_right = 6.0F;

inline constexpr float link_gap = 14.0F;
inline constexpr std::uint64_t max_voice_bytes = 10ULL * 1024ULL * 1024ULL;

/// Stores an editor status message into a fixed buffer.
void set_message(char *message, std::string_view text);

/// Parses a whole decimal number with no trailing text, rejecting values that
/// overflow or are not finite, so a scene coordinate never saves `inf`.
std::optional<float> parse_finite_float(std::string_view text);

/// Parses a whole decimal integer in `0~255`, the range a theme color channel
/// stores; anything else is rejected instead of silently becoming zero.
std::optional<int> parse_channel_value(std::string_view text);

/// The first preset whose name matches exactly; empty when the preset was
/// renamed or removed while its voice import was running.
std::optional<std::size_t>
preset_index_by_name(const data::character &character, std::string_view name);

/// The two fixed parts of a generated asset name,
/// `<prefix>_<number>.<extension>`. Bundled because two adjacent text
/// arguments transpose into a file name nobody can predict from the call
/// site.
struct file_name_parts {
    std::string_view prefix;
    std::string_view extension;
};

/// Finds an unused file path in `directory` with the given prefix and
/// extension; empty when the directory is empty or no name came free.
/// @throws std::bad_alloc when formatting the candidate name allocates.
std::string unique_file(const std::string &directory,
                        const file_name_parts &parts);

/// Builds the relative asset path for an imported file.
std::string relative_path(std::string_view category, std::string_view id,
                          std::string_view absolute);

/// Short random id used as the stored stem of an imported music file.
/// @throws std::bad_alloc when formatting the id allocates.
std::string random_music_id();

/// A file conversion carried out off the main thread.
struct import_job {
    core::dialog_kind kind = core::dialog_kind::None;
    std::string source;

    /// Absolute path of the stored asset, resolved before the job is queued.
    std::string target;

    /// Snapshots taken when the job was queued, so the worker never reads
    /// live editor state.
    std::size_t owner_index = 0;

    /// The script a ScriptVoice import belongs to.
    std::size_t script_index = 0;

    /// The scene or line slot the import replaces, when the kind uses one.
    std::size_t slot_index = 0;

    /// The preset a voice import belongs to, named so a delete or reorder while
    /// the worker runs cannot bind the voice to another preset.
    std::string preset_name;

    /// Display name of a picked music file, from the source path's stem.
    std::string label;

    /// Normalized gain of a picked music file, computed by the worker.
    float gain = 1.0F;

    /// Written by the worker: whether the conversion produced a file.
    bool ok = false;

    /// Written by the worker: untranslated reason for a failure.
    std::string failure;

    /// Stored by the worker last, so the main thread can tell this job apart
    /// from any other task that the shared pool finished.
    std::atomic<bool> finished{false};

    /// Carries out the conversion this job asked for on a worker thread and
    /// records its outcome in `ok` and `failure`; `finished` is set by the
    /// caller once this returns.
    /// @throws std::bad_alloc or std::runtime_error when conversion fails.
    void run_import_job();
};
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_EDITOR_H
