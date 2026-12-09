#pragma once

namespace manotete::game::core {

struct state;

/** Takes the path a finished file dialog stored and starts the matching job.
    Runs once per frame before the screens draw. */
void process_dialog_result(state &game);

} // namespace manotete::game::core
