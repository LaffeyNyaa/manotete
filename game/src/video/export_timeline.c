#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/video/export_timeline_walk.h"
#include "manotete/game/video/timeline.h"

static mano_status_t grow(void **items, size_t *capacity, size_t element_size) {
    const size_t next = *capacity == 0U ? 4U : *capacity * 2U;
    void *block = realloc(*items, next * element_size);

    if (block == NULL) {
        return MANO_ERR_INVALID;
    }

    *items = block;
    *capacity = next;
    return MANO_OK;
}

mano_status_t
mano_video_export_line_list_push(mano_video_export_line_list_t *list,
                                 const mano_video_export_line_t *line) {
    if (list == NULL || line == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity &&
        grow((void **)&list->items, &list->capacity,
             sizeof(mano_video_export_line_t)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    mano_video_export_line_t *copy = &list->items[list->count];
    *copy = *line;
    copy->text = NULL;
    copy->voice_path = NULL;
    copy->music_path = NULL;

    (void)mano_play_set_text(&copy->text, line->text,
                             line->text != NULL ? strlen(line->text) : 0U);

    (void)mano_play_set_text(&copy->voice_path, line->voice_path,
                             line->voice_path != NULL ? strlen(line->voice_path)
                                                      : 0U);

    (void)mano_play_set_text(&copy->music_path, line->music_path,
                             line->music_path != NULL ? strlen(line->music_path)
                                                      : 0U);

    ++list->count;
    return MANO_OK;
}

mano_status_t
mano_video_timeline_line_list_push(mano_video_timeline_line_list_t *list,
                                   mano_video_timeline_line_t entry) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity &&
        grow((void **)&list->items, &list->capacity,
             sizeof(mano_video_timeline_line_t)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    list->items[list->count++] = entry;
    return MANO_OK;
}

mano_status_t mano_video_double_list_push(mano_video_double_list_t *list,
                                          double value) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity &&
        grow((void **)&list->items, &list->capacity, sizeof(double)) !=
            MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    list->items[list->count++] = value;
    return MANO_OK;
}

void mano_video_export_line_destroy(mano_video_export_line_t *line) {
    if (line == NULL) {
        return;
    }

    free(line->text);
    free(line->voice_path);
    free(line->music_path);
    line->text = NULL;
    line->voice_path = NULL;
    line->music_path = NULL;
}

void mano_video_export_plan_destroy(mano_video_export_plan_t *plan) {
    if (plan == NULL) {
        return;
    }

    for (size_t i = 0; i < plan->lines.count; ++i) {
        mano_video_export_line_destroy(&plan->lines.items[i]);
    }

    free(plan->lines.items);
    free(plan->pcm_path);
    memset(plan, 0, sizeof(*plan));
}

void mano_video_export_timeline_destroy(
    mano_video_export_timeline_t *timeline) {
    if (timeline == NULL) {
        return;
    }

    free(timeline->lines.items);
    free(timeline->voice_seconds.items);
    memset(timeline, 0, sizeof(*timeline));
}

void mano_video_audio_result_destroy(mano_video_audio_result_t *result) {
    if (result == NULL) {
        return;
    }

    mano_video_export_timeline_destroy(&result->timeline);
    free(result->error);
    result->error = NULL;
}

mano_status_t
mano_video_export_plan_copy(mano_video_export_plan_t *target,
                            const mano_video_export_plan_t *source) {
    if (target == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_video_export_plan_t copy = *source;
    copy.lines = (mano_video_export_line_list_t){0};
    copy.pcm_path = NULL;

    (void)mano_play_set_text(&copy.pcm_path, source->pcm_path,
                             source->pcm_path != NULL ? strlen(source->pcm_path)
                                                      : 0U);

    for (size_t i = 0; i < source->lines.count; ++i) {
        const mano_status_t status = mano_video_export_line_list_push(
            &copy.lines, &source->lines.items[i]);

        if (status != MANO_OK) {
            mano_video_export_plan_destroy(&copy);
            return status;
        }
    }

    mano_video_export_plan_destroy(target);
    *target = copy;
    return MANO_OK;
}

mano_status_t
mano_video_export_timeline_copy(mano_video_export_timeline_t *target,
                                const mano_video_export_timeline_t *source) {
    if (target == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_video_export_timeline_t copy = *source;
    copy.lines = (mano_video_timeline_line_list_t){0};
    copy.voice_seconds = (mano_video_double_list_t){0};

    for (size_t i = 0; i < source->lines.count; ++i) {
        (void)mano_video_timeline_line_list_push(&copy.lines,
                                                 source->lines.items[i]);
    }

    for (size_t i = 0; i < source->voice_seconds.count; ++i) {
        (void)mano_video_double_list_push(&copy.voice_seconds,
                                          source->voice_seconds.items[i]);
    }

    mano_video_export_timeline_destroy(target);
    *target = copy;
    return MANO_OK;
}

static int pacing_frames(double seconds, int frame_rate) {
    const double value = ceil(seconds * (double)frame_rate);
    return value < 1.0 ? 1 : (int)value;
}

mano_video_export_timeline_t
mano_video_build_export_timeline(const mano_video_export_plan_t *plan,
                                 const double *voice_seconds,
                                 size_t voice_seconds_count) {
    mano_video_export_timeline_t timeline = {0};

    if (plan == NULL || plan->frame_rate <= 0) {
        return timeline;
    }

    const int frame_rate = plan->frame_rate;
    const double seconds_per_frame = 1.0 / (double)frame_rate;

    for (size_t i = 0; i < voice_seconds_count; ++i) {
        (void)mano_video_double_list_push(&timeline.voice_seconds,
                                          voice_seconds[i]);
    }

    const mano_video_export_timeline_walk_config_t config = {
        .plan = plan,
        .voice_seconds = timeline.voice_seconds.items,
        .voice_seconds_count = timeline.voice_seconds.count,
        .timeline = &timeline,
        .frame_rate = frame_rate,
        .seconds_per_frame = seconds_per_frame,
        .fade_in_frames =
            pacing_frames(MANO_VIDEO_EXPORT_SCENE_FADE_IN_SECONDS, frame_rate),
        .fade_out_frames =
            pacing_frames(MANO_VIDEO_EXPORT_SCENE_FADE_OUT_SECONDS, frame_rate),
        .delay_frames =
            pacing_frames(MANO_VIDEO_EXPORT_LINE_DELAY_SECONDS, frame_rate),
    };

    mano_video_export_timeline_walk_t *walk =
        mano_video_export_timeline_walk_create(&config);

    if (walk == NULL) {
        mano_video_export_timeline_destroy(&timeline);
        return (mano_video_export_timeline_t){0};
    }

    const int frame = mano_video_export_timeline_walk_run(walk);

    const double per_frame =
        mano_video_export_timeline_walk_seconds_per_frame(walk);

    mano_video_export_timeline_walk_destroy(walk);

    timeline.frame_count = frame;
    timeline.duration = (double)frame * per_frame;
    return timeline;
}
