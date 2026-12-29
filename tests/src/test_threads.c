#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <threads.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/tests/test_harness.h"

#define THREAD_TEST_WAIT_MS 3000ULL

typedef struct thread_test_shared {
    atomic_int completed;
    atomic_int executed;
    atomic_int discarded;
    atomic_bool gate;
    atomic_int started;
} thread_test_shared;

static void thread_test_pause(long milliseconds) {
    const long nanoseconds = milliseconds * 1000000L;
    const struct timespec pause = {0, nanoseconds};
    (void)thrd_sleep(&pause, NULL);
}

static bool thread_test_wait(atomic_int *counter, int target) {
    const unsigned long long deadline =
        mano_tests_now_ms() + THREAD_TEST_WAIT_MS;

    while (atomic_load(counter) < target && mano_tests_now_ms() < deadline) {
        thread_test_pause(1L);
    }

    return atomic_load(counter) >= target;
}

static mano_task_pool_job_t thread_test_pool_job(void (*run)(void *context),
                                                 void *context) {
    return (mano_task_pool_job_t){.run = run, .context = context};
}

static mano_background_task_t thread_test_background(void (*run)(void *context),
                                                     void *context) {
    const mano_background_task_t job = {
        .run = run,
        .context = context,
    };

    return job;
}

static void thread_test_pool_work(void *context) {
    thread_test_shared *shared = context;
    atomic_fetch_add(&shared->completed, 1);
    atomic_fetch_add(&shared->executed, 1);
}

static void thread_test_pool_discard(void *context) {
    thread_test_shared *shared = context;
    atomic_fetch_add(&shared->discarded, 1);
}

// Holds its worker until another thread opens the gate, so jobs queued behind
// it are still waiting when the pool or set is torn down.
static void thread_test_blocker(void *context) {
    thread_test_shared *shared = context;
    atomic_store(&shared->started, 1);

    while (!atomic_load(&shared->gate)) {
        thread_test_pause(1L);
    }

    atomic_fetch_add(&shared->completed, 1);
}

static int thread_test_releaser(void *context) {
    thread_test_pause(20L);
    atomic_store((atomic_bool *)context, true);
    return 0;
}

static void thread_test_background_job(void *context) {
    thread_test_shared *shared = context;
    atomic_fetch_add(&shared->completed, 1);
}

static void thread_test_reset(thread_test_shared *shared) {
    atomic_init(&shared->completed, 0);
    atomic_init(&shared->executed, 0);
    atomic_init(&shared->discarded, 0);
    atomic_init(&shared->gate, false);
    atomic_init(&shared->started, false);
}

static void thread_test_pool_round_trip(thread_test_shared *shared) {
    mano_task_pool_t *pool = NULL;

    const mano_task_pool_job_t work =
        thread_test_pool_job(thread_test_pool_work, shared);

    const mano_task_pool_job_t discard =
        thread_test_pool_job(thread_test_pool_discard, shared);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_task_pool_create(0, &pool));

    MANO_CHECK_EQ_INT(MANO_OK, mano_task_pool_create(2, &pool));

    MANO_REQUIRE(pool != NULL);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_task_pool_submit(
                          pool,
                          (mano_task_pool_job_t){.run = NULL, .context = NULL},
                          discard));

    for (int index = 0; index < 8; ++index) {
        MANO_CHECK_EQ_INT(MANO_OK, mano_task_pool_submit(pool, work, discard));
    }

    MANO_CHECK(thread_test_wait(&shared->completed, 8));
    MANO_CHECK_EQ_INT(8, atomic_load(&shared->executed));
    MANO_CHECK_EQ_INT(8, mano_task_pool_pending(pool));

    int collected = 0;

    while (mano_task_pool_poll(pool)) {
        ++collected;
    }

    MANO_CHECK_EQ_INT(8, collected);
    MANO_CHECK_EQ_INT(8, atomic_load(&shared->discarded));
    MANO_CHECK_EQ_INT(0, mano_task_pool_pending(pool));
    mano_task_pool_destroy(pool);
}

static void thread_test_pool_destroy_discards(thread_test_shared *shared) {
    mano_task_pool_t *pool = NULL;

    const mano_task_pool_job_t blocker =
        thread_test_pool_job(thread_test_blocker, shared);

    const mano_task_pool_job_t work =
        thread_test_pool_job(thread_test_pool_work, shared);

    const mano_task_pool_job_t discard =
        thread_test_pool_job(thread_test_pool_discard, shared);

    MANO_REQUIRE(MANO_OK == mano_task_pool_create(1, &pool));

    MANO_CHECK_EQ_INT(MANO_OK, mano_task_pool_submit(pool, blocker, discard));

    MANO_CHECK(thread_test_wait(&shared->started, 1));

    for (int index = 0; index < 3; ++index) {
        MANO_CHECK_EQ_INT(MANO_OK, mano_task_pool_submit(pool, work, discard));
    }

    thrd_t releaser;

    MANO_REQUIRE(thrd_success ==
                 thrd_create(&releaser, thread_test_releaser, &shared->gate));

    mano_task_pool_destroy(pool);
    (void)thrd_join(releaser, NULL);

    // The running job ran, the 3 queued jobs never did, and every discard
    // (queued and finished-but-uncollected) ran exactly once.
    MANO_CHECK_EQ_INT(1, atomic_load(&shared->completed));
    MANO_CHECK_EQ_INT(0, atomic_load(&shared->executed));
    MANO_CHECK_EQ_INT(4, atomic_load(&shared->discarded));
}

static void thread_test_background_set(thread_test_shared *shared) {
    mano_background_task_set_t *set = NULL;

    const mano_background_task_t job =
        thread_test_background(thread_test_background_job, shared);

    const mano_background_task_t blocker =
        thread_test_background(thread_test_blocker, shared);

    MANO_CHECK_EQ_INT(MANO_OK, mano_background_task_set_create(&set));

    MANO_REQUIRE(set != NULL);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_background_task_set_start(
                          set, thread_test_background(NULL, NULL)));

    for (int index = 0; index < 4; ++index) {
        MANO_CHECK_EQ_INT(MANO_OK, mano_background_task_set_start(set, job));
    }

    MANO_CHECK(thread_test_wait(&shared->completed, 4));

    MANO_CHECK_EQ_INT(4, mano_background_task_set_size(set));

    thread_test_pause(5L);
    mano_background_task_set_reap(set);

    MANO_CHECK_EQ_INT(0, mano_background_task_set_size(set));

    MANO_CHECK_EQ_INT(MANO_OK, mano_background_task_set_start(set, blocker));

    MANO_CHECK(thread_test_wait(&shared->started, 1));

    thread_test_pause(5L);
    mano_background_task_set_reap(set);

    MANO_CHECK_EQ_INT(1, mano_background_task_set_size(set));

    atomic_store(&shared->gate, true);
    mano_background_task_set_join_all(set);

    MANO_CHECK_EQ_INT(0, mano_background_task_set_size(set));

    MANO_CHECK_EQ_INT(5, atomic_load(&shared->completed));
    mano_background_task_set_destroy(set);
}

void mano_tests_threads(void) {
    thread_test_shared shared;
    thread_test_reset(&shared);

    mano_task_pool_destroy(NULL);
    mano_background_task_set_destroy(NULL);
    MANO_CHECK(!mano_task_pool_poll(NULL));

    thread_test_pool_round_trip(&shared);

    thread_test_reset(&shared);
    thread_test_pool_destroy_discards(&shared);

    thread_test_reset(&shared);
    thread_test_background_set(&shared);
}
