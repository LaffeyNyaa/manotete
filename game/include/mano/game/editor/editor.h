#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "mano/game/core/state.h"

namespace mano::game::editor {

inline constexpr float map_scale = 80.0f;
inline constexpr float map_top = 58.0f;
inline constexpr float zoom_min = 0.4f;
inline constexpr float zoom_max = 3.0f;
inline constexpr float zoom_step = 1.12f;
inline constexpr float zoom_ease_rate = 14.0f;
inline constexpr float scene_card_width = 160.0f;
inline constexpr float scene_card_height = 96.0f;

/** Card label metrics at zoom 1, in dp. Layout is baked once at zoom_max, so
    these are multiplied by zoom_max when a card is created and the whole canvas
    is then scaled down as the camera zooms; labels stay crisp on downscale. */
inline constexpr float card_label_size = 18.0f;

inline constexpr float card_label_bar = 28.0f;
inline constexpr float card_yaw_chip = 18.0f;
inline constexpr float card_yaw_glyph = 12.0f;
inline constexpr float card_yaw_top = 4.0f;
inline constexpr float card_yaw_right = 6.0f;

inline constexpr float link_gap = 14.0f;
inline constexpr std::uint64_t max_voice_bytes = 10ULL * 1024ULL * 1024ULL;

void enter_character_list(core::state &game);

void enter_map_list(core::state &game);

data::character *current_character(core::state &game);

data::map *current_map(core::state &game);

data::scene *current_scene(core::state &game);

/** Resolves a relative asset path to a loaded texture. */
engine::gpu::texture_id resolve_texture(core::state &game,
                                        const char *relative);

/** Stores an editor status message into a fixed buffer. */
void set_message(char *message, const char *text);

/** Finds an unused file path with the given prefix and extension. */
std::string unique_file(const char *directory, const char *prefix,
                        const char *extension);

/** Builds the relative asset path for an imported file. */
std::string relative_path(const char *category, const char *id,
                          const char *absolute);

bool extension_is(const char *path, const char *extension);

/** Drops the cached texture of a relative asset path. */
void forget_texture(core::state &game, const std::string &relative);

/** Deletes the data of a pending card deletion. */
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

    /** Display name of a picked music file, from the source path's stem. */
    std::string label;

    /** Normalized gain of a picked music file, computed by the worker. */
    float gain = 1.0f;

    /** Written by the worker: whether the conversion produced a file. */
    bool ok = false;

    /** Written by the worker: untranslated reason for a failure. */
    std::string failure;

    /** Stored by the worker last, so the main thread can tell this job apart
        from any other task that the shared pool finished. */
    std::atomic<bool> finished{false};
};

/** Queues a picked file for conversion on a worker thread. */
void start_import(core::state &game, core::dialog_kind kind, const char *path);

/** Collects a finished conversion and applies it to the edited data. */
void poll_import(core::state &game);

} // namespace mano::game::editor
