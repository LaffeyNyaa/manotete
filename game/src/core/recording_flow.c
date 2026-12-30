#include "manotete/game/core/recording_flow.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"

typedef struct prune_job {
    const mano_game_hooks_t *hooks;
    char *root;
    char *keep_directory;
} prune_job_t;

struct mano_recording_flow {
    const mano_game_hooks_t *hooks;
    mano_task_pool_t *tasks;
    void *library;
    void *recorder;
    void *playback;
    char *root;
    size_t recording_export_index;
    double play_position;
    double play_duration;
    bool play_loading;
    bool play_failed;
    bool play_paused;
    bool play_seeking;
};

static void prune_work(void *context) {
    prune_job_t *job = context;

    if (job->hooks->prune_recordings != NULL) {
        job->hooks->prune_recordings(job->hooks->user, job->root,
                                     job->keep_directory);
    }

    free(job->root);
    free(job->keep_directory);
    free(job);
}

static void clear_playback(mano_recording_flow_t *flow) {
    if (flow->playback != NULL && flow->hooks->playback_destroy != NULL) {
        flow->hooks->playback_destroy(flow->hooks->user, flow->playback);
    }

    flow->playback = NULL;
}

mano_recording_flow_t *
mano_recording_flow_create(const mano_game_hooks_t *hooks,
                           mano_task_pool_t *tasks) {
    if (hooks == NULL) {
        return NULL;
    }

    mano_recording_flow_t *flow = calloc(1U, sizeof(*flow));

    if (flow == NULL) {
        return NULL;
    }

    flow->hooks = hooks;
    flow->tasks = tasks;
    return flow;
}

void mano_recording_flow_destroy(mano_recording_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    mano_recording_flow_shutdown(flow);
    free(flow->root);
    free(flow);
}

void mano_recording_flow_start_playback(mano_recording_flow_t *flow,
                                        const char *directory,
                                        size_t directory_size) {
    if (flow == NULL || directory == NULL || directory_size == 0U) {
        return;
    }

    mano_recording_flow_stop_playback(flow);

    if (flow->hooks->playback_create != NULL) {
        flow->playback = flow->hooks->playback_create(
            flow->hooks->user, directory, directory_size);
    }

    flow->play_loading = true;
    flow->play_failed = false;
    flow->play_position = 0.0;
    flow->play_duration = 0.0;

    if (flow->hooks->reset_play != NULL) {
        flow->hooks->reset_play(flow->hooks->user);
    }
}

void mano_recording_flow_stop_playback(mano_recording_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    clear_playback(flow);
    flow->play_loading = false;
    flow->play_failed = false;
    flow->play_paused = false;
    flow->play_seeking = false;
    flow->play_position = 0.0;
    flow->play_duration = 0.0;

    if (flow->hooks->set_active_play != NULL) {
        flow->hooks->set_active_play(flow->hooks->user, NULL, NULL);
    }
}

void mano_recording_flow_request_seek(mano_recording_flow_t *flow,
                                      double seconds) {
    if (flow != NULL && flow->playback != NULL &&
        flow->hooks->playback_seek != NULL) {
        flow->hooks->playback_seek(flow->hooks->user, flow->playback, seconds);
    }
}

void mano_recording_flow_toggle_pause(mano_recording_flow_t *flow) {
    if (flow != NULL && flow->playback != NULL &&
        flow->hooks->playback_toggle_pause != NULL) {
        flow->hooks->playback_toggle_pause(flow->hooks->user, flow->playback);
    }
}

void mano_recording_flow_begin_session_recording(mano_recording_flow_t *flow) {
    if (flow != NULL && flow->recorder == NULL &&
        flow->hooks->begin_session_recording != NULL) {
        flow->hooks->begin_session_recording(flow->hooks->user);
    }
}

void mano_recording_flow_end_session_recording(mano_recording_flow_t *flow) {
    if (flow != NULL && flow->recorder != NULL &&
        flow->hooks->end_session_recording != NULL) {
        flow->hooks->end_session_recording(flow->hooks->user);
    }
}

void mano_recording_flow_update(mano_recording_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    if (flow->recorder != NULL && flow->hooks->recorder_update != NULL) {
        bool finished = false;
        char *directory = NULL;

        flow->hooks->recorder_update(flow->hooks->user, flow->recorder,
                                     &finished, &directory);

        if (finished) {
            flow->recorder = NULL;

            if (flow->tasks != NULL && directory != NULL &&
                flow->hooks->prune_recordings != NULL) {
                prune_job_t *job = calloc(1U, sizeof(*job));

                if (job != NULL) {
                    job->hooks = flow->hooks;

                    (void)mano_settings_set_text(
                        &job->root, flow->root,
                        flow->root != NULL ? strlen(flow->root) : 0U);

                    (void)mano_settings_set_text(&job->keep_directory,
                                                 directory, strlen(directory));

                    const mano_task_pool_job_t work = {prune_work, job};
                    const mano_task_pool_job_t discard = {NULL, NULL};

                    if (mano_task_pool_submit(flow->tasks, work, discard) !=
                        MANO_OK) {
                        free(job->root);
                        free(job->keep_directory);
                        free(job);
                    }
                }
            }

            free(directory);
        }
    }

    if (flow->playback != NULL && flow->hooks->playback_update != NULL) {
        char *error = NULL;

        flow->hooks->playback_update(
            flow->hooks->user, flow->playback, &flow->play_position,
            &flow->play_duration, &flow->play_loading, &flow->play_failed,
            &flow->play_paused, &flow->play_seeking, &error);

        if (flow->play_failed && error != NULL) {
            const char *title =
                mano_locale_tr(mano_locale_instance(), "recordingErrorOpen",
                               sizeof("recordingErrorOpen") - 1U);

            const char *body = error;

            if (flow->hooks->on_error != NULL) {
                flow->hooks->on_error(
                    flow->hooks->user, title != NULL ? title : "",
                    title != NULL ? strlen(title) : 0U, body, strlen(body));
            }
        }

        free(error);
    }
}

void mano_recording_flow_shutdown(mano_recording_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    if (flow->recorder != NULL && flow->hooks->end_session_recording != NULL) {
        flow->hooks->end_session_recording(flow->hooks->user);
    }

    flow->recorder = NULL;
    clear_playback(flow);
}

void mano_recording_flow_set_root(mano_recording_flow_t *flow, const char *root,
                                  size_t root_size) {
    if (flow == NULL) {
        return;
    }

    (void)mano_settings_set_text(&flow->root, root, root_size);
}

void mano_recording_flow_set_tasks(mano_recording_flow_t *flow,
                                   mano_task_pool_t *tasks) {
    if (flow != NULL) {
        flow->tasks = tasks;
    }
}

void *mano_recording_flow_library(const mano_recording_flow_t *flow) {
    return flow != NULL ? flow->library : NULL;
}

void mano_recording_flow_set_library(mano_recording_flow_t *flow,
                                     void *library) {
    if (flow != NULL) {
        flow->library = library;
    }
}

void *mano_recording_flow_recorder(const mano_recording_flow_t *flow) {
    return flow != NULL ? flow->recorder : NULL;
}

void mano_recording_flow_set_recorder(mano_recording_flow_t *flow,
                                      void *recorder) {
    if (flow != NULL) {
        flow->recorder = recorder;
    }
}

void *mano_recording_flow_playback(const mano_recording_flow_t *flow) {
    return flow != NULL ? flow->playback : NULL;
}

double mano_recording_flow_play_position(const mano_recording_flow_t *flow) {
    return flow != NULL ? flow->play_position : 0.0;
}

void mano_recording_flow_set_play_position(mano_recording_flow_t *flow,
                                           double value) {
    if (flow != NULL) {
        flow->play_position = value;
    }
}

double mano_recording_flow_play_duration(const mano_recording_flow_t *flow) {
    return flow != NULL ? flow->play_duration : 0.0;
}

void mano_recording_flow_set_play_duration(mano_recording_flow_t *flow,
                                           double value) {
    if (flow != NULL) {
        flow->play_duration = value;
    }
}

bool mano_recording_flow_play_loading(const mano_recording_flow_t *flow) {
    return flow != NULL && flow->play_loading;
}

void mano_recording_flow_set_play_loading(mano_recording_flow_t *flow,
                                          bool value) {
    if (flow != NULL) {
        flow->play_loading = value;
    }
}

bool mano_recording_flow_play_failed(const mano_recording_flow_t *flow) {
    return flow != NULL && flow->play_failed;
}

void mano_recording_flow_set_play_failed(mano_recording_flow_t *flow,
                                         bool value) {
    if (flow != NULL) {
        flow->play_failed = value;
    }
}

bool mano_recording_flow_play_paused(const mano_recording_flow_t *flow) {
    return flow != NULL && flow->play_paused;
}

void mano_recording_flow_set_play_paused(mano_recording_flow_t *flow,
                                         bool value) {
    if (flow != NULL) {
        flow->play_paused = value;
    }
}

bool mano_recording_flow_play_seeking(const mano_recording_flow_t *flow) {
    return flow != NULL && flow->play_seeking;
}

void mano_recording_flow_set_play_seeking(mano_recording_flow_t *flow,
                                          bool value) {
    if (flow != NULL) {
        flow->play_seeking = value;
    }
}

size_t
mano_recording_flow_recording_export_index(const mano_recording_flow_t *flow) {
    return flow != NULL ? flow->recording_export_index : 0U;
}

void mano_recording_flow_set_recording_export_index(mano_recording_flow_t *flow,
                                                    size_t value) {
    if (flow != NULL) {
        flow->recording_export_index = value;
    }
}
