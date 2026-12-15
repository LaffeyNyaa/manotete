#ifndef MANOTETE_GAME_EDITOR_EDITOR_H
#define MANOTETE_GAME_EDITOR_EDITOR_H

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/game/core/state.h"

namespace manotete::game::editor {
inline constexpr float map_scale = 80.0F;
inline constexpr float map_top = 58.0F;
inline constexpr float zoom_min = 0.4F;
inline constexpr float zoom_max = 3.0F;
inline constexpr float zoom_step = 1.12F;
inline constexpr float zoom_ease_rate = 14.0F;
inline constexpr float scene_card_width = 160.0F;
inline constexpr float scene_card_height = 96.0F;

/** Card label metrics at zoom 1 in dp: layout is baked at zoom_max and the
    canvas scales down, keeping labels crisp on downscale. */
inline constexpr float card_label_size = 18.0F;

inline constexpr float card_label_bar = 28.0F;
inline constexpr float card_yaw_chip = 18.0F;
inline constexpr float card_yaw_glyph = 12.0F;
inline constexpr float card_yaw_top = 4.0F;
inline constexpr float card_yaw_right = 6.0F;

inline constexpr float link_gap = 14.0F;
inline constexpr std::uint64_t max_voice_bytes = 10ULL * 1024ULL * 1024ULL;

void enter_character_list(core::state &game);

void enter_map_list(core::state &game);

data::character *current_character(core::state &game);

data::map *current_map(core::state &game);

data::scene *current_scene(core::state &game);

/** Resolves a relative asset path to a loaded texture. */
engine::gpu::texture_id resolve_texture(core::state &game,
                                        std::string_view relative);

/** Stores an editor status message into a fixed buffer. */
void set_message(char *message, std::string_view text);

/** Parses a whole decimal number with no trailing text, rejecting values that
    overflow or are not finite, so a scene coordinate never saves `inf`. */
std::optional<float> parse_finite_float(std::string_view text);

/** Parses a whole decimal integer in `0~255`, the range a theme color channel
    stores; anything else is rejected instead of silently becoming zero. */
std::optional<int> parse_channel_value(std::string_view text);

/** The first preset whose name matches exactly; empty when the preset was
    renamed or removed while its voice import was running. */
std::optional<std::size_t>
preset_index_by_name(const data::character &character, std::string_view name);

/** The two fixed parts of a generated asset name,
   `<prefix>_<number>.<extension>`. Bundled because two adjacent text
   arguments transpose into a file name nobody can predict from the call
   site. */
struct file_name_parts {
    std::string_view prefix;
    std::string_view extension;
};

/** Finds an unused file path in `directory` with the given prefix and
   extension; empty when the directory is empty or no name came free. */
std::string unique_file(const std::string &directory,
                        const file_name_parts &parts);

/** Builds the relative asset path for an imported file. */
std::string relative_path(std::string_view category, std::string_view id,
                          std::string_view absolute);

void forget_texture(core::state &game, const std::string &relative);

void execute_delete(core::state &game);

/** A file conversion carried out off the main thread. */
struct import_job {
    core::dialog_kind kind = core::dialog_kind::None;
    std::string source;

    /** Absolute path of the stored asset, resolved before the job is queued. */
    std::string target;

    /** Snapshots taken when the job was queued, so the worker never reads
        live editor state. */
    std::size_t owner_index = 0;

    /** The script a ScriptVoice import belongs to. */
    std::size_t script_index = 0;

    /** The scene or line slot the import replaces, when the kind uses one. */
    std::size_t slot_index = 0;

    /** The preset a voice import belongs to, named so a delete or reorder while
        the worker runs cannot bind the voice to another preset. */
    std::string preset_name;

    /** Display name of a picked music file, from the source path's stem. */
    std::string label;

    /** Normalized gain of a picked music file, computed by the worker. */
    float gain = 1.0F;

    /** Written by the worker: whether the conversion produced a file. */
    bool ok = false;

    /** Written by the worker: untranslated reason for a failure. */
    std::string failure;

    /** Stored by the worker last, so the main thread can tell this job apart
        from any other task that the shared pool finished. */
    std::atomic<bool> finished{false};
};

/** Queues a picked file for conversion on a worker thread. */
void start_import(core::state &game, core::dialog_kind kind,
                  std::string_view path);

/** Collects a finished conversion and applies it to the edited data. */
void poll_import(core::state &game);
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_EDITOR_H
