#pragma once

namespace mano::engine::platform {
class app;
}

namespace mano::engine::gpu {
class renderer;
}

namespace mano::engine::ui {
class context;
}

namespace mano::apps {

/** Holds the transition black until the shader warm-up and the glyph prebake
    finish, so nothing pops in late; false when the window closed meanwhile. */
bool run_loading_splash(mano::engine::platform::app &app,
                        mano::engine::gpu::renderer &gpu,
                        mano::engine::ui::context &ui);

} // namespace mano::apps
