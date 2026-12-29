#ifndef MANO_GAME_VIDEO_TIMELINE_TYPES_H
#define MANO_GAME_VIDEO_TIMELINE_TYPES_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// The rate both the streaming mix and the decoded music share, so a voice's
/// ratio and its block layout are measured against the same clock.
#define MANO_VIDEO_EXPORT_AUDIO_RATE 48000

/// Timing constants shared by the script preview and the exporter, so an
/// exported video paces every line exactly like the preview.
#define MANO_VIDEO_EXPORT_SCENE_FADE_IN_SECONDS 0.35
#define MANO_VIDEO_EXPORT_SCENE_FADE_OUT_SECONDS 0.35
#define MANO_VIDEO_EXPORT_SCENE_FADE_SECONDS                                   \
    (MANO_VIDEO_EXPORT_SCENE_FADE_IN_SECONDS +                                 \
     MANO_VIDEO_EXPORT_SCENE_FADE_OUT_SECONDS)
#define MANO_VIDEO_EXPORT_LINE_DELAY_SECONDS 5.0
#define MANO_VIDEO_EXPORT_TYPING_SPEED 32.0

/// How one streaming pass over the soundtrack ended.
typedef enum mano_video_mix_status {
    MANO_VIDEO_MIX_FINISHED = 0,
    MANO_VIDEO_MIX_CANCELLED,
} mano_video_mix_status_t;

/// One dialogue line as the exporter snapshots it, with every asset path
/// already resolved so the audio worker never touches the game data. Text and
/// path members are owned, NULL when empty.
typedef struct mano_video_export_line {
    char *text;
    char *voice_path;

    /// Empty stops the track that was playing; the path changes only when the
    /// line selects different music.
    char *music_path;

    float music_gain;
    bool has_scene;
    int scene;
    bool has_script_scene;
    int script_scene;
    bool indoor_echo;
} mano_video_export_line_t;

typedef struct mano_video_export_line_list {
    mano_video_export_line_t *items;
    size_t count;
    size_t capacity;
} mano_video_export_line_list_t;

/// Everything the background audio renderer needs.
typedef struct mano_video_export_plan {
    mano_video_export_line_list_t lines;
    int frame_rate;
    float voice_volume;
    float music_volume;

    /// Where the interleaved 48 kHz stereo 16-bit PCM is written.
    char *pcm_path;
} mano_video_export_plan_t;

typedef struct mano_video_timeline_line {
    size_t index;
    int start_frame;
    double start;
    double voice;
} mano_video_timeline_line_t;

typedef struct mano_video_timeline_line_list {
    mano_video_timeline_line_t *items;
    size_t count;
    size_t capacity;
} mano_video_timeline_line_list_t;

typedef struct mano_video_double_list {
    double *items;
    size_t count;
    size_t capacity;
} mano_video_double_list_t;

/// The frame-aligned schedule of an export.
typedef struct mano_video_export_timeline {
    mano_video_timeline_line_list_t lines;
    double duration;
    int frame_count;

    /// Decoded voice duration per line, zero for silent lines.
    mano_video_double_list_t voice_seconds;
} mano_video_export_timeline_t;

/// Result of the background audio render; the exporter copies it out once the
/// worker reports completion. `progress` is relaxed-atomic because the
/// progress dialog reads it while the worker is still preparing.
typedef struct mano_video_audio_result {
    mano_video_export_timeline_t timeline;
    bool ok;
    bool cancelled;
    bool write_failed;
    char *error;
    _Atomic float progress;
} mano_video_audio_result_t;

/// Appends an owned copy of `line` to `list`.
mano_status_t
mano_video_export_line_list_push(mano_video_export_line_list_t *list,
                                 const mano_video_export_line_t *line);

/// Appends `entry` to `list`.
mano_status_t
mano_video_timeline_line_list_push(mano_video_timeline_line_list_t *list,
                                   mano_video_timeline_line_t entry);

/// Appends `value` to `list`.
mano_status_t mano_video_double_list_push(mano_video_double_list_t *list,
                                          double value);

/// Deep-copies `source` into `target`, releasing any previous contents.
mano_status_t
mano_video_export_plan_copy(mano_video_export_plan_t *target,
                            const mano_video_export_plan_t *source);

/// Deep-copies `source` into `target`, releasing any previous contents.
mano_status_t
mano_video_export_timeline_copy(mano_video_export_timeline_t *target,
                                const mano_video_export_timeline_t *source);

/// Releases the texts and lists owned by one export line.
void mano_video_export_line_destroy(mano_video_export_line_t *line);

/// Releases the lines and PCM path owned by one export plan.
void mano_video_export_plan_destroy(mano_video_export_plan_t *plan);

/// Releases all lists of an export timeline.
void mano_video_export_timeline_destroy(mano_video_export_timeline_t *timeline);

/// Releases the timeline and error text of an audio result.
void mano_video_audio_result_destroy(mano_video_audio_result_t *result);

#endif // MANO_GAME_VIDEO_TIMELINE_TYPES_H
