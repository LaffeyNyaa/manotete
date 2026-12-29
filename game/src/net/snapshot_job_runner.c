#include <string.h>

#include "manotete/game/net/script_host.h"

void mano_snapshot_run_job(const mano_script_snapshot_job_t *job,
                           mano_script_snapshot_result_t *result) {
    if (result == NULL) {
        return;
    }

    *result = mano_run_snapshot_job(job);
}
