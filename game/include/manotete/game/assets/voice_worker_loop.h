#ifndef MANOTETE_GAME_ASSETS_VOICE_WORKER_LOOP_H
#define MANOTETE_GAME_ASSETS_VOICE_WORKER_LOOP_H

#include <string>

#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice_pipeline.h"

namespace manotete::game::assets {
/// The loader and worker thread bodies of one voice runtime; both run until
/// the runtime is told to stop.
class voice_worker_loop {
  public:
    /// Whether `path` already has a usable clone, so the public API can answer
    /// without crossing the worker.
    /// @param runtime Runtime whose prepared samples are inspected.
    /// @param path Sample path to look up.
    /// @return True when the sample is settled.
    static bool holds(voice_runtime &runtime, const std::string &path);

    /// Loads the local translation model, then reports the runtime's readiness
    /// and wakes every waiter.
    /// @param runtime Runtime whose model is loaded into place.
    static void run_loader(voice_runtime &runtime);

    /// Runs requests and preparations until the runtime stops.
    /// @param runtime Runtime the worker serves.
    static void run_worker(voice_runtime &runtime);

  private:
    /// One item the worker thread took off the runtime: either a stop signal,
    /// a sample to prepare, or an utterance to run, with the model it needs.
    struct worker_unit {
        bool stop = false;
        bool prepare = false;
        voice_request request;
        std::string speaker_path;
        engine::inference::bridge *model = nullptr;
    };

    /// Blocks until the runtime has work or stops, then returns the item the
    /// worker should handle next.
    /// @param runtime Runtime the worker serves.
    /// @param needs_local Whether the worker needs the local translation model.
    /// @return The next unit, marked as a stop when the runtime is stopping.
    static worker_unit take_unit(voice_runtime &runtime, bool needs_local);
};
} // namespace manotete::game::assets

#endif // MANOTETE_GAME_ASSETS_VOICE_WORKER_LOOP_H
