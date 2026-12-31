#include "manotete/tools/format/run.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <windows.h>
#define mano_getcwd _getcwd
// MSVC deprecates the POSIX name of strdup.
#define mano_strdup _strdup
#else
#include <unistd.h>
#define mano_getcwd getcwd
#define mano_strdup strdup
#endif

#include "manotete/tools/format/blank.h"
#include "manotete/tools/format/blank_c.h"
#include "manotete/tools/format/blank_cmake.h"
#include "manotete/tools/format/outcome.h"
#include "manotete/tools/format/outcome_types.h"
#include "manotete/tools/format/pool.h"
#include "manotete/tools/format/process.h"
#include "manotete/tools/format/status.h"
#include "manotete/tools/format/targets.h"
#include "manotete/tools/format/targets_types.h"
#include "manotete/tools/format/text.h"

static const char MANO_PRETTIER_TOOL[] = "prettier@3.10.3";

static const size_t MANO_BATCH_SIZE = 40U;

// Batch jobs only spawn processes, so they never need one worker per core.
static const size_t MANO_MAX_BATCH_WORKERS = 8U;

// The final pass applies the blank-line rules, which is CPU-bound work.
static const size_t MANO_MAX_FINAL_WORKERS = 16U;

#define MANO_MAX_PATH_BYTES 4096U

static const char *const MANO_TOOL_NAMES[] = {"",
                                              "clang-format",
                                              "",
                                              "cmake-format",
                                              MANO_PRETTIER_TOOL,
                                              MANO_PRETTIER_TOOL,
                                              MANO_PRETTIER_TOOL};

static const char *parser_for_group(mano_format_group_t group) {
    switch (group) {
    case MANO_GROUP_PRETTIER_JSON:
        return "json";
    case MANO_GROUP_PRETTIER_MARKDOWN:
        return "markdown";
    case MANO_GROUP_PRETTIER_YAML:
        return "yaml";
    default:
        return "";
    }
}

typedef mano_status_t (*command_builder_t)(
    const char *parser, char *const *paths, size_t count, const char *root,
    const char *tool_path, const char **argv, size_t argv_size, size_t *argc);

static mano_status_t build_clang_command(const char *parser, char *const *paths,
                                         size_t count, const char *root,
                                         const char *tool_path,
                                         const char **argv, size_t argv_size,
                                         size_t *argc) {
    (void)parser;
    size_t style_size = strlen(root) + 32U;
    char *style = malloc(style_size);

    if (!style) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

#ifdef _WIN32
    snprintf(style, style_size, "--style=file:%s\\.clang-format", root);
#else
    snprintf(style, style_size, "--style=file:%s/.clang-format", root);
#endif

    argv[(*argc)++] = tool_path;
    argv[(*argc)++] = "-i";
    argv[(*argc)++] = style;

    for (size_t index = 0; index < count; index++) {
        argv[(*argc)++] = paths[index];
    }

    (void)argv_size;
    return MANO_OK;
}

static mano_status_t build_cmake_command(const char *parser, char *const *paths,
                                         size_t count, const char *root,
                                         const char *tool_path,
                                         const char **argv, size_t argv_size,
                                         size_t *argc) {
    (void)parser;
    size_t config_size = strlen(root) + 32U;
    char *config = malloc(config_size);

    if (!config) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

#ifdef _WIN32
    snprintf(config, config_size, "%s\\.cmake-format.json", root);
#else
    snprintf(config, config_size, "%s/.cmake-format.json", root);
#endif

    argv[(*argc)++] = tool_path;
    argv[(*argc)++] = "-c";
    argv[(*argc)++] = config;
    argv[(*argc)++] = "-i";

    for (size_t index = 0; index < count; index++) {
        argv[(*argc)++] = paths[index];
    }

    (void)argv_size;
    return MANO_OK;
}

static mano_status_t
build_prettier_command(const char *parser, char *const *paths, size_t count,
                       const char *root, const char *tool_path,
                       const char **argv, size_t argv_size, size_t *argc) {
    (void)root;
    (void)argv_size;
    argv[(*argc)++] = tool_path;
    argv[(*argc)++] = "--yes";
    argv[(*argc)++] = MANO_PRETTIER_TOOL;
    argv[(*argc)++] = "--write";
    argv[(*argc)++] = "--parser";
    argv[(*argc)++] = parser;
    argv[(*argc)++] = "--tab-width";
    argv[(*argc)++] = "2";
    argv[(*argc)++] = "--end-of-line";
    argv[(*argc)++] = "lf";

    for (size_t index = 0; index < count; index++) {
        argv[(*argc)++] = paths[index];
    }

    return MANO_OK;
}

static command_builder_t builder_for_group(mano_format_group_t group) {
    switch (group) {
    case MANO_GROUP_CLANG:
    case MANO_GROUP_SHADER:
        return build_clang_command;
    case MANO_GROUP_CMAKE:
        return build_cmake_command;
    case MANO_GROUP_PRETTIER_JSON:
    case MANO_GROUP_PRETTIER_MARKDOWN:
    case MANO_GROUP_PRETTIER_YAML:
        return build_prettier_command;
    default:
        return NULL;
    }
}

static const char *tool_path_for_group(mano_format_group_t group,
                                       const char *clang_path,
                                       const char *cmake_path,
                                       const char *prettier_path) {
    switch (group) {
    case MANO_GROUP_CLANG:
    case MANO_GROUP_SHADER:
        return clang_path;
    case MANO_GROUP_CMAKE:
        return cmake_path;
    default:
        return prettier_path;
    }
}

static void free_string_array(char **items, size_t count) {
    for (size_t index = 0; index < count; index++) {
        free(items[index]);
    }

    free(items);
}

// ---- batch phase ----

// State shared by every batch job. ``outcomes`` and ``first_error`` are only
// touched under ``mutex``; ``tool_failed`` needs no lock because every text
// index belongs to exactly one batch job.
typedef struct batch_shared_t {
    mano_outcome_list_t *outcomes;
    mano_pool_mutex_t *mutex;
    const mano_targets_t *targets;
    const char *root;
    bool *tool_failed;
    mano_status_t first_error;
} batch_shared_t;

// One (group, batch) work unit; its file index range is exclusive to it.
typedef struct batch_job_t {
    mano_format_group_t group;
    command_builder_t builder;
    const char *tool_path;
    size_t start;
    size_t count;
    size_t batch;
    batch_shared_t *shared;
} batch_job_t;

// Record a batch failure under the shared lock; takes ownership of
// ``message``.
static mano_status_t batch_push_failure(batch_job_t *job, size_t entry,
                                        size_t text_index, char *message) {
    mano_pool_mutex_lock(job->shared->mutex);

    mano_status_t status = mano_outcome_push_failure(
        job->shared->outcomes, 1, (long long)job->group, (long long)job->batch,
        (long long)entry, text_index, message);

    mano_pool_mutex_unlock(job->shared->mutex);
    return status;
}

static mano_status_t run_batch_job(void *argument) {
    batch_job_t *job = argument;
    batch_shared_t *shared = job->shared;
    const mano_targets_t *targets = shared->targets;
    mano_status_t status = MANO_OK;

    char **paths = malloc(job->count * sizeof(char *));
    size_t built = 0;

    if (!paths) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    for (size_t entry = 0; entry < job->count && status == MANO_OK; entry++) {
        size_t text_index =
            targets->groups[job->group].items[job->start + entry];
        paths[entry] = mano_strdup(targets->text_files[text_index].path);
        built = entry + 1U;

        if (!paths[entry]) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        }
    }

    size_t argv_size = 12U + job->count;
    const char **argv = NULL;
    size_t argc = 0;

    if (status == MANO_OK) {
        argv = malloc(argv_size * sizeof(char *));

        if (!argv) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        }
    }

    if (status == MANO_OK) {
        status =
            job->builder(parser_for_group(job->group), paths, job->count,
                         shared->root, job->tool_path, argv, argv_size, &argc);
    }

    mano_process_result_t result;
    result.status = MANO_OK;
    result.exit_code = 0;
    result.output = NULL;

    if (status == MANO_OK) {
        argv[argc] = NULL;
        // Batches discard their output; failures are re-run per file.
        status = mano_process_run(argv, argc, shared->root, false, &result);
    }

    free(argv);
    free_string_array(paths, built);

    if (status == MANO_OK && result.exit_code != 0) {
        for (size_t entry = 0; entry < job->count && status == MANO_OK;
             entry++) {
            size_t text_index =
                targets->groups[job->group].items[job->start + entry];
            char *single_path[1];
            single_path[0] = targets->text_files[text_index].path;
            const char *single_argv[16];
            size_t single_argc = 0;

            status = job->builder(parser_for_group(job->group), single_path, 1,
                                  shared->root, job->tool_path, single_argv,
                                  16U, &single_argc);

            if (status != MANO_OK) {
                break;
            }

            single_argv[single_argc] = NULL;
            mano_process_result_t single_result;
            single_result.status = MANO_OK;
            single_result.exit_code = 0;
            single_result.output = NULL;

            mano_status_t rerun = mano_process_run(
                single_argv, single_argc, shared->root, true, &single_result);

            if (rerun != MANO_OK) {
                status = rerun;
                break;
            }

            if (single_result.exit_code != 0) {
                char *message_text =
                    mano_outcome_strip_copy(single_result.output);

                if (message_text) {
                    size_t head_size = strlen(MANO_TOOL_NAMES[job->group]) +
                                       strlen(single_path[0]) + 40U;

                    char *head = malloc(head_size);

                    if (!head) {
                        free(message_text);
                        status = MANO_ERROR_OUT_OF_MEMORY;
                    } else {
                        snprintf(head, head_size, "! %s could not process %s:",
                                 MANO_TOOL_NAMES[job->group], single_path[0]);

                        char *message =
                            mano_outcome_join_lines(head, message_text);
                        free(head);
                        free(message_text);

                        if (!message) {
                            status = MANO_ERROR_OUT_OF_MEMORY;
                        } else {
                            status = batch_push_failure(job, entry, text_index,
                                                        message);
                        }
                    }
                } else {
                    status = batch_push_failure(job, entry, text_index, NULL);
                }

                // This index belongs to this job alone, so the write needs no
                // lock.
                shared->tool_failed[text_index] = true;
            }

            free(single_result.output);
        }
    }

    if (status != MANO_OK) {
        // First error wins; the pool reports that the run aborted.
        mano_pool_mutex_lock(shared->mutex);

        if (shared->first_error == MANO_OK) {
            shared->first_error = status;
        }

        mano_pool_mutex_unlock(shared->mutex);
    }

    return status;
}

// ---- final pass: blank lines, then the final newline ----

// One per-file work unit. The result counters and ``changed`` are written only
// by this job, because every text index belongs to exactly one of them; the
// main thread aggregates the counters once the pool is drained.
typedef struct final_job_t {
    size_t index;
    const char *path;
    mano_outcome_list_t *outcomes;
    mano_pool_mutex_t *mutex;
    char *const *before;
    const bool *tool_failed;
    const mano_format_group_t *group_of;
    bool *changed;
    size_t formatted;
    size_t unchanged;
    size_t newline;
} final_job_t;

static mano_status_t final_push_failure(final_job_t *job, const char *message) {
    mano_pool_mutex_lock(job->mutex);

    mano_status_t status =
        mano_outcome_push_final_failure(job->outcomes, job->index, message);

    mano_pool_mutex_unlock(job->mutex);
    return status;
}

static mano_status_t run_final_job(void *argument) {
    final_job_t *job = argument;
    size_t index = job->index;
    mano_status_t status = MANO_OK;

    mano_text_result_t read;
    status = mano_text_read_file(job->path, 0U, &read);

    if (status != MANO_OK) {
        return final_push_failure(job,
                                  mano_outcome_describe_status(read.status));
    }

    char *data = read.text;
    bool failed = false;
    bool blank_same = true;
    mano_format_group_t group = job->group_of[index];

    // Prettier groups get no blank pass, matching the C pipeline.
    if (!job->tool_failed[index] &&
        (group == MANO_GROUP_CLANG || group == MANO_GROUP_SHADER ||
         group == MANO_GROUP_CMAKE)) {
        mano_blank_rules_t rules = group == MANO_GROUP_CMAKE
                                       ? mano_blank_rules_cmake()
                                       : mano_blank_rules_c();

        char *blank = NULL;
        mano_status_t applied = mano_blank_apply(data, &rules, &blank);

        if (applied == MANO_ERROR_OUT_OF_MEMORY) {
            free(data);
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        if (applied != MANO_OK) {
            status =
                final_push_failure(job, mano_outcome_describe_status(applied));

            failed = true;
        } else if (strcmp(blank, data) == 0) {
            free(blank);
        } else {
            blank_same = strcmp(blank, job->before[index]) == 0;
            mano_status_t written = mano_text_write_file(job->path, blank);

            if (written != MANO_OK) {
                status = final_push_failure(
                    job, mano_outcome_describe_status(written));

                failed = true;
                free(blank);
            } else {
                free(data);
                data = blank;
            }
        }
    }

    if (!failed) {
        char *final = mano_text_fix_final_newline(data);

        if (!final) {
            free(data);
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        if (strcmp(final, data) != 0) {
            mano_status_t written = mano_text_write_file(job->path, final);

            if (written != MANO_OK) {
                status = final_push_failure(
                    job, mano_outcome_describe_status(written));

                failed = true;
            }
        }

        if (!failed && !job->tool_failed[index]) {
            if (strcmp(final, job->before[index]) != 0) {
                job->formatted++;
                // Single writer: this job owns ``changed[index]``.
                job->changed[index] = true;

                if (blank_same) {
                    job->newline++;
                }
            } else {
                job->unchanged++;
            }
        }

        free(final);
    }

    free(data);
    return status;
}

// ---- main flow ----

// A missing tool is a hard error: report every missing one, then stop.
static bool require_tools(const mano_targets_t *targets, char **clang_path,
                          char **cmake_path, char **prettier_path) {
    const char *required[3];
    char **slots[3];
    size_t required_count = 0;

    if (targets->groups[MANO_GROUP_CLANG].count > 0U) {
        required[required_count] = "clang-format";
        slots[required_count] = clang_path;
        required_count++;
    }

    if (targets->groups[MANO_GROUP_CMAKE].count > 0U) {
        required[required_count] = "cmake-format";
        slots[required_count] = cmake_path;
        required_count++;
    }

    if (targets->groups[MANO_GROUP_PRETTIER_JSON].count > 0U ||
        targets->groups[MANO_GROUP_PRETTIER_MARKDOWN].count > 0U ||
        targets->groups[MANO_GROUP_PRETTIER_YAML].count > 0U) {
        required[required_count] = "npx";
        slots[required_count] = prettier_path;
        required_count++;
    }

    bool missing = false;

    for (size_t index = 0; index < required_count; index++) {
        if (mano_process_resolve(required[index], slots[index]) != MANO_OK) {
            fprintf(stderr, "error: %s not found in PATH.\n", required[index]);
            missing = true;
        }
    }

    return !missing;
}

mano_status_t mano_run_format(void) {
    char root[MANO_MAX_PATH_BYTES];

    if (!mano_getcwd(root, sizeof(root))) {
        fprintf(stderr, "Cannot determine the working directory\n");
        return MANO_ERROR_IO;
    }

    mano_targets_t targets;
    mano_status_t status = mano_targets_collect(root, &targets);

    mano_outcome_list_t *outcomes =
        status == MANO_OK ? mano_outcome_list_create() : NULL;
    mano_counts_t counts;
    memset(&counts, 0, sizeof(counts));
    counts.skipped = targets.skipped;

    char **before = NULL;
    bool *tool_failed = NULL;
    bool *changed = NULL;
    mano_format_group_t *group_of = NULL;
    char *clang_path = NULL;
    char *cmake_path = NULL;
    char *prettier_path = NULL;
    mano_pool_mutex_t *mutex = NULL;
    mano_pool_t *pool = NULL;
    batch_job_t *jobs = NULL;
    void **tasks = NULL;
    final_job_t *final_jobs = NULL;
    size_t job_count = 0;
    size_t before_built = 0;

    if (status == MANO_OK && !outcomes) {
        status = MANO_ERROR_OUT_OF_MEMORY;
    }

    if (status == MANO_OK && targets.text_count > 0U) {
        before = malloc(targets.text_count * sizeof(char *));
        tool_failed = calloc(targets.text_count, sizeof(bool));
        changed = calloc(targets.text_count, sizeof(bool));
        group_of = malloc(targets.text_count * sizeof(mano_format_group_t));

        if (!before || !tool_failed || !changed || !group_of) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        }
    }

    if (status == MANO_OK) {
        for (size_t index = 0; index < targets.text_count; index++) {
            before[index] = mano_strdup(targets.text_files[index].data);
            before_built = index + 1U;
            group_of[index] = MANO_GROUP_NONE;

            if (!before[index]) {
                status = MANO_ERROR_OUT_OF_MEMORY;
                break;
            }
        }
    }

    if (status == MANO_OK) {
        for (size_t group = 0; group < MANO_GROUP_COUNT; group++) {
            for (size_t entry = 0; entry < targets.groups[group].count;
                 entry++) {
                group_of[targets.groups[group].items[entry]] =
                    (mano_format_group_t)group;
            }
        }
    }

    if (status == MANO_OK &&
        !require_tools(&targets, &clang_path, &cmake_path, &prettier_path)) {
        status = MANO_ERROR_EXTERNAL;
    }

    if (status == MANO_OK) {
        size_t total_batches = 0;

        for (size_t group = 0; group < MANO_GROUP_COUNT; group++) {
            total_batches +=
                (targets.groups[group].count + MANO_BATCH_SIZE - 1U) /
                MANO_BATCH_SIZE;
        }

        jobs =
            malloc((total_batches ? total_batches : 1U) * sizeof(batch_job_t));
        tasks = malloc((total_batches ? total_batches : 1U) * sizeof(void *));
        mutex = mano_pool_mutex_create();

        if (!jobs || !tasks || !mutex) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        }
    }

    if (status == MANO_OK) {
        size_t worker_count = mano_pool_suggested_workers();

        if (worker_count > MANO_MAX_BATCH_WORKERS) {
            worker_count = MANO_MAX_BATCH_WORKERS;
        }

        mano_pool_result_t pool_result = mano_pool_create(worker_count);

        if (pool_result.status != MANO_OK) {
            status = pool_result.status;
        } else {
            pool = pool_result.pool;
        }
    }

    if (status == MANO_OK) {
        batch_shared_t shared;
        shared.outcomes = outcomes;
        shared.mutex = mutex;
        shared.targets = &targets;
        shared.root = root;
        shared.tool_failed = tool_failed;
        shared.first_error = MANO_OK;

        // One job per (group, batch); the jobs are independent because their
        // file index ranges are disjoint. Shader files take part only in the
        // final pass, so their group gets no batch job.
        for (size_t group = 0; group < MANO_GROUP_COUNT; group++) {
            if (group == MANO_GROUP_NONE || group == MANO_GROUP_SHADER) {
                continue;
            }

            size_t total = targets.groups[group].count;
            size_t batches = (total + MANO_BATCH_SIZE - 1U) / MANO_BATCH_SIZE;

            for (size_t batch = 0; batch < batches; batch++) {
                size_t start = batch * MANO_BATCH_SIZE;
                size_t count = total - start < MANO_BATCH_SIZE
                                   ? total - start
                                   : MANO_BATCH_SIZE;
                batch_job_t *job = &jobs[job_count];
                job->group = (mano_format_group_t)group;
                job->builder = builder_for_group(job->group);
                job->tool_path = tool_path_for_group(job->group, clang_path,
                                                     cmake_path, prettier_path);
                job->start = start;
                job->count = count;
                job->batch = batch;
                job->shared = &shared;
                tasks[job_count] = job;
                job_count++;
            }
        }

        status = mano_pool_run(pool, tasks, job_count, run_batch_job);

        if (status != MANO_OK && shared.first_error != MANO_OK) {
            status = shared.first_error;
        }
    }

    if (status == MANO_OK && targets.text_count > 0U) {
        final_jobs = malloc(targets.text_count * sizeof(final_job_t));
        void **final_tasks = malloc(targets.text_count * sizeof(void *));

        if (!final_jobs || !final_tasks) {
            status = MANO_ERROR_OUT_OF_MEMORY;
        } else {
            for (size_t index = 0; index < targets.text_count; index++) {
                final_job_t *job = &final_jobs[index];
                job->index = index;
                job->path = targets.text_files[index].path;
                job->outcomes = outcomes;
                job->mutex = mutex;
                job->before = before;
                job->tool_failed = tool_failed;
                job->group_of = group_of;
                job->changed = changed;
                job->formatted = 0U;
                job->unchanged = 0U;
                job->newline = 0U;
                final_tasks[index] = job;
            }

            size_t worker_count = mano_pool_suggested_workers();

            if (worker_count > MANO_MAX_FINAL_WORKERS) {
                worker_count = MANO_MAX_FINAL_WORKERS;
            }

            mano_pool_result_t pool_result = mano_pool_create(worker_count);

            if (pool_result.status != MANO_OK) {
                status = pool_result.status;
            } else {
                status = mano_pool_run(pool_result.pool, final_tasks,
                                       targets.text_count, run_final_job);
                mano_pool_destroy(pool_result.pool);
            }
        }

        free(final_tasks);
    }

    if (status == MANO_OK) {
        // Aggregation happens on the main thread after the pool is drained.
        for (size_t index = 0; index < targets.text_count; index++) {
            counts.formatted += final_jobs[index].formatted;
            counts.unchanged += final_jobs[index].unchanged;
            counts.newline += final_jobs[index].newline;
        }
    }

    if (status == MANO_OK) {
        counts.failed = mano_outcome_list_failed_count(outcomes);
        mano_outcome_report(root, outcomes, &targets, changed, &counts);
    } else {
        fprintf(stderr, "format failed: %d\n", (int)status);
    }

    for (size_t index = 0; index < before_built; index++) {
        free(before[index]);
    }

    free(before);
    free(tool_failed);
    free(changed);
    free(group_of);
    free(clang_path);
    free(cmake_path);
    free(prettier_path);
    free(jobs);
    free(tasks);
    free(final_jobs);
    mano_pool_mutex_destroy(mutex);
    mano_pool_destroy(pool);
    mano_outcome_list_destroy(outcomes);
    mano_targets_release(&targets);

    if (status != MANO_OK) {
        return status;
    }

    return counts.failed > 0U ? MANO_ERROR_EXTERNAL : MANO_OK;
}
