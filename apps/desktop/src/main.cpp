#if defined(__ANDROID__) || defined(_WIN32)
#include <SDL3/SDL_main.h>
#endif

#include <span>

#include "manotete/apps/application.h"

int main(int argc, char *argv[]) {
    manotete::apps::application app;
    return app.run(std::span(argv, argc));
}
