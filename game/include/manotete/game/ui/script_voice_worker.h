#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_WORKER_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_WORKER_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "manotete/game/ui/script_voice_job.h"

namespace manotete::game::ui::detail {
/// One voice job's backend stage: it opens or reuses the batch's translation
/// session, translates the line, clones the online voice, streams the speech
/// back and encodes the OGG. Kept apart from the batch bookkeeping so the
/// worker never reaches the editor's state.
class script_voice_worker {
  public:
    /// Marks the job with its failure and reports the stage as not done, so a
    /// caller reads `return fail(job, failure::Backend);` instead of restating
    /// the two-step convention at every exit.
    /// @param job In-flight job whose error is recorded.
    /// @param value Failure the caller detected.
    /// @return Always false, so a stage can return it directly.
    static bool fail(script_voice::voice_job &job, script_voice::failure value);

    /// Normalizes the delivered speech, converts it and writes it as an OGG
    /// next to its script, staging the file so no reader sees a half-written
    /// header.
    /// @param job In-flight job whose voice paths and error are used.
    /// @param pcm Mono samples the service delivered, normalized in place.
    /// @param sample_rate Sample rate of `pcm` in hertz.
    /// @throws std::exception when encoding or writing the staged file fails.
    static void encode_speech(script_voice::voice_job &job,
                              std::vector<std::int16_t> &pcm, int sample_rate);

    /// Opens the local translation session a job that chose the local backend
    /// needs, or reuses the one an earlier job of this batch already opened, so
    /// the batch pays for the model load once.
    /// @param state Mutable batch state holding the shared bridge.
    /// @param job In-flight job whose failure is recorded.
    /// @param cancelled Callable answering whether the batch was cancelled.
    /// @return True when a bridge is ready; false when the job failed.
    /// @throws std::bad_alloc when the bridge session is created.
    static bool prepare_local_bridge(script_voice::job_manager &state,
                                     script_voice::voice_job &job,
                                     const std::function<bool()> &cancelled);

    /// Translates `job.text` into `speech`; returns false after setting the
    /// job's failure when the backend could not produce a translation.
    /// @param state Mutable batch state holding the translation backends.
    /// @param job In-flight job whose text is translated.
    /// @param cancelled Callable answering whether the batch was cancelled.
    /// @param speech Output receiving the translated text.
    /// @return True when a translation was produced; false on failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool translate_speech(script_voice::job_manager &state,
                                 script_voice::voice_job &job,
                                 const std::function<bool()> &cancelled,
                                 std::string &speech);

    /// Clones the sample into the configured online voice and streams the
    /// speech back; reports the failure through the job.
    /// @param state Mutable batch state holding the online session.
    /// @param job In-flight job whose voice is synthesized.
    /// @param speech Text spoken by the service.
    /// @param cancelled Callable answering whether the batch was cancelled.
    /// @param pcm Output receiving the delivered samples.
    /// @param sample_rate Output receiving the delivered sample rate.
    /// @return True when speech arrived; false on failure.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static bool synthesize_online(script_voice::job_manager &state,
                                  script_voice::voice_job &job,
                                  const std::string &speech,
                                  const std::function<bool()> &cancelled,
                                  std::vector<std::int16_t> &pcm,
                                  int &sample_rate);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_WORKER_H
