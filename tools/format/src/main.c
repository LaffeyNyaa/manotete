#include "manotete/tools/format/run.h"
#include "manotete/tools/format/status.h"

int main(void) {
    mano_status_t status = mano_run_format();
    return status == MANO_OK ? 0 : 1;
}
