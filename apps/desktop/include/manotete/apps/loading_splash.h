#pragma once

namespace manotete::engine::platform {
class app;
}

namespace manotete::engine::gpu {
class renderer;
}

namespace manotete::engine::ui {
class context;
}

namespace manotete::apps {

/** Holds the transition black until the shader warm-up and the glyph prebake
    finish, so nothing pops in late; false when the window closed meanwhile. */
bool run_loading_splash(manotete::engine::platform::app &app,
                        manotete::engine::gpu::renderer &gpu,
                        manotete::engine::ui::context &ui);

} // namespace manotete::apps
