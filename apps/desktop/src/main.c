#if defined(__ANDROID__) || defined(_WIN32)
#include <SDL3/SDL_main.h>
#endif

#include "manotete/apps/application.h"

int main(int argc, char *argv[]) {
    mano_application_t *app = mano_application_create();

    if (app == NULL) {
        return 1;
    }

    const int result = mano_application_run(app, argc, argv);
    mano_application_destroy(app);
    return result;
}
