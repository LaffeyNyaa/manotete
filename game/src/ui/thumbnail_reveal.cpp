#include "manotete/game/ui/thumbnail_reveal.h"

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
float thumbnail_reveal_helpers::advance_thumbnail_reveal(frame &frame,
                                                         fade &value,
                                                         bool ready,
                                                         bool hold_black) {
    if (hold_black && !ready) {
        value.reset();
    } else {
        value.sync(ready);
    }

    screen_helpers::advance_fade(frame, value);

    return value.current;
}
} // namespace manotete::game::ui
