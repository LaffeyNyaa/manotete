#include "manotete/game/ui/thumbnail_reveal.h"

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
float advance_thumbnail_reveal(frame_state &frame, fade &value, bool ready,
                               bool hold_black) {
    if (hold_black && !ready) {
        value.reset();
    } else {
        value.sync(ready);
    }

    advance_fade(frame, value);

    return value.current;
}
} // namespace manotete::game::ui
