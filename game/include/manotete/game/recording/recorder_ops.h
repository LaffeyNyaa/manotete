#ifndef MANOTETE_GAME_RECORDING_RECORDER_OPS_H
#define MANOTETE_GAME_RECORDING_RECORDER_OPS_H

#include <string>

namespace manotete::game::recording {
/// Recovers unfinished recordings left by a previous run.
class recorder_ops {
  public:
    /// Finalizes recordings left behind by a crashed session, before the
    /// library is first shown. Runs on a worker.
    static void recover_recordings(const std::string &root);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_RECORDER_OPS_H
