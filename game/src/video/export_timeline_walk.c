#include "manotete/game/video/export_timeline_walk.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/video/timeline_types.h"

static int pacing_frames(double seconds, int frame_rate) {
    const double value = ceil(seconds * (double)frame_rate);
    return value < 1.0 ? 1 : (int)value;
}

static int typing_frames(size_t codepoints, int frame_rate) {
    const double value = ceil((double)codepoints * (double)frame_rate /
                              MANO_VIDEO_EXPORT_TYPING_SPEED);

    return value < 1.0 ? 1 : (int)value;
}

struct mano_video_export_timeline_walk {
    const mano_video_export_plan_t *plan;
    const double *voice_seconds;
    size_t voice_seconds_count;
    mano_video_export_timeline_t *timeline;

    int frame_rate;
    double seconds_per_frame;
    int fade_in_frames;
    int fade_out_frames;
    int delay_frames;

    size_t line_index;
    bool has_typer_line;
    size_t typer_line;
    bool has_shown_scene;
    int shown_scene;

    mano_video_fade_state_t fade;
    int line_fade_frames;
    int typer_frames;
    int typer_frames_needed;
    int delay_frame_count;
    int voice_frames;
    int frame;

    bool played;
    bool typer_complete;
    bool voice_mode;
    bool voice_finished;
};

static void walk_tick_voice(mano_video_export_timeline_walk_t *walk) {
    if (!walk->voice_mode || walk->voice_finished) {
        return;
    }

    if (walk->voice_frames > 0) {
        --walk->voice_frames;
    }

    if (walk->voice_frames <= 0) {
        walk->voice_frames = 0;
        walk->voice_finished = true;
    }
}

static void walk_reset_line(mano_video_export_timeline_walk_t *walk) {
    const mano_video_export_line_t *line =
        &walk->plan->lines.items[walk->line_index];

    const char *text = line->text != NULL ? line->text : "";

    walk->has_typer_line = true;
    walk->typer_line = walk->line_index;
    walk->typer_frames = 0;
    walk->delay_frame_count = 0;
    walk->voice_frames = 0;
    walk->typer_complete = false;

    walk->typer_frames_needed =
        typing_frames(mano_utf8_count(text, strlen(text)), walk->frame_rate);
}

static mano_status_t walk_step_fade(mano_video_export_timeline_walk_t *walk,
                                    bool has_scene, int scene) {
    if (walk->fade == MANO_VIDEO_FADE_NONE && walk->has_shown_scene &&
        (!has_scene || scene != walk->shown_scene)) {
        walk->fade = MANO_VIDEO_FADE_IN;
        walk->line_fade_frames = 0;
    }

    const bool was_fading_in = walk->fade == MANO_VIDEO_FADE_IN;

    if (walk->fade == MANO_VIDEO_FADE_IN) {
        ++walk->line_fade_frames;

        if (walk->line_fade_frames >= walk->fade_in_frames) {
            walk->fade = MANO_VIDEO_FADE_OUT;
            walk->line_fade_frames = 0;
        }
    } else if (walk->fade == MANO_VIDEO_FADE_OUT) {
        ++walk->line_fade_frames;

        if (walk->line_fade_frames >= walk->fade_out_frames) {
            walk->fade = MANO_VIDEO_FADE_NONE;
            walk->line_fade_frames = 0;
        }
    }

    if (was_fading_in && walk->fade == MANO_VIDEO_FADE_OUT) {
        walk->has_shown_scene = has_scene;
        walk->shown_scene = scene;
    }

    if (walk->fade != MANO_VIDEO_FADE_NONE) {
        return MANO_OK;
    }

    walk->has_shown_scene = has_scene;
    walk->shown_scene = scene;
    return MANO_ERR_INVALID;
}

static void walk_begin_line(mano_video_export_timeline_walk_t *walk) {
    walk->played = true;
    walk->typer_frames = 0;
    walk->delay_frame_count = 0;
    walk->voice_frames = 0;
    walk->typer_complete = false;
    walk->voice_mode = false;
    walk->voice_finished = false;

    double voice = 0.0;

    if (walk->line_index < walk->voice_seconds_count &&
        isfinite(walk->voice_seconds[walk->line_index]) &&
        walk->voice_seconds[walk->line_index] > 0.0) {
        voice = walk->voice_seconds[walk->line_index];
    }

    mano_video_timeline_line_t entry = {0};
    entry.index = walk->line_index;
    entry.start_frame = walk->frame;
    entry.start = (double)walk->frame * walk->seconds_per_frame;
    entry.voice = voice;

    (void)mano_video_timeline_line_list_push(&walk->timeline->lines, entry);

    if (voice > 0.0) {
        walk->voice_mode = true;
        walk->voice_frames = pacing_frames(voice, walk->frame_rate);
        walk->voice_finished = walk->voice_frames <= 0;
    }
}

static void walk_advance_line(mano_video_export_timeline_walk_t *walk) {
    ++walk->line_index;
    walk->played = false;
    walk->voice_mode = false;
    walk->voice_finished = false;
    walk->voice_frames = 0;
}

static mano_video_walk_step_t
walk_advance_voice_gate(mano_video_export_timeline_walk_t *walk) {
    if (!walk->voice_finished || !walk->typer_complete) {
        return MANO_VIDEO_WALK_REPEAT;
    }

    if (walk->line_index + 1U >= walk->plan->lines.count) {
        return MANO_VIDEO_WALK_LAST;
    }

    walk_advance_line(walk);
    return MANO_VIDEO_WALK_REPEAT;
}

static mano_video_walk_step_t
walk_advance_delay_gate(mano_video_export_timeline_walk_t *walk) {
    ++walk->delay_frame_count;

    if (walk->delay_frame_count < walk->delay_frames) {
        return MANO_VIDEO_WALK_REPEAT;
    }

    if (walk->line_index + 1U >= walk->plan->lines.count) {
        return MANO_VIDEO_WALK_LAST;
    }

    walk_advance_line(walk);
    return MANO_VIDEO_WALK_REPEAT;
}

mano_video_export_timeline_walk_t *mano_video_export_timeline_walk_create(
    const mano_video_export_timeline_walk_config_t *config) {
    if (config == NULL || config->plan == NULL || config->timeline == NULL ||
        config->frame_rate <= 0) {
        return NULL;
    }

    mano_video_export_timeline_walk_t *walk = calloc(1U, sizeof(*walk));

    if (walk == NULL) {
        return NULL;
    }

    walk->plan = config->plan;
    walk->voice_seconds = config->voice_seconds;
    walk->voice_seconds_count = config->voice_seconds_count;
    walk->timeline = config->timeline;
    walk->frame_rate = config->frame_rate;
    walk->seconds_per_frame = config->seconds_per_frame;
    walk->fade_in_frames = config->fade_in_frames;
    walk->fade_out_frames = config->fade_out_frames;
    walk->delay_frames = config->delay_frames;
    return walk;
}

void mano_video_export_timeline_walk_destroy(
    mano_video_export_timeline_walk_t *walk) {
    free(walk);
}

int mano_video_export_timeline_walk_run(
    mano_video_export_timeline_walk_t *walk) {
    if (walk == NULL) {
        return 0;
    }

    while (walk->line_index < walk->plan->lines.count) {
        walk_tick_voice(walk);

        const mano_video_export_line_t *line =
            &walk->plan->lines.items[walk->line_index];

        const bool has_scene = line->has_script_scene;
        const int scene = line->script_scene;

        if (!walk->has_typer_line || walk->typer_line != walk->line_index) {
            walk_reset_line(walk);
        }

        if (walk_step_fade(walk, has_scene, scene) == MANO_OK) {
            ++walk->frame;
            continue;
        }

        if (!walk->played) {
            walk_begin_line(walk);
        }

        ++walk->typer_frames;

        if (walk->typer_frames >= walk->typer_frames_needed) {
            walk->typer_complete = true;
        }

        if (walk->voice_mode) {
            if (walk_advance_voice_gate(walk) == MANO_VIDEO_WALK_LAST) {
                ++walk->frame;
                break;
            }

            ++walk->frame;
            continue;
        }

        if (!walk->typer_complete) {
            ++walk->frame;
            continue;
        }

        if (walk_advance_delay_gate(walk) == MANO_VIDEO_WALK_LAST) {
            ++walk->frame;
            break;
        }

        ++walk->frame;
    }

    return walk->frame;
}

double mano_video_export_timeline_walk_seconds_per_frame(
    const mano_video_export_timeline_walk_t *walk) {
    return walk != NULL ? walk->seconds_per_frame : 1.0;
}
