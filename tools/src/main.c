#include "manotete/tools/run.h"
#include "manotete/tools/status.h"

int main(void) {
    mano_status_t status = mano_run_format();
    return status == MANO_OK ? 0 : 1;
}
