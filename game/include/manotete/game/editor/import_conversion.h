#ifndef MANOTETE_GAME_EDITOR_IMPORT_CONVERSION_H
#define MANOTETE_GAME_EDITOR_IMPORT_CONVERSION_H

#include "manotete/engine/media/clip.h"
#include "manotete/game/editor/editor.h"

namespace manotete::game::editor {
/// Turns the file a job picked into the asset its target names: an image is
/// decoded, scaled and re-encoded as WebP, a voice or music file is decoded,
/// loudness-normalized and re-encoded as OGG, and every outcome is recorded in
/// the job for the main thread to apply.
class import_conversion {
  public:
    /// Converts `job`'s source into its target and records the outcome in the
    /// job's `ok`, `failure` and `gain`.
    /// @param job In-flight job carrying the source, the target and the kind.
    /// @throws std::bad_alloc when decoding, encoding or logging allocates.
    static void run(import_job &job);

  private:
    /// Which rejection rules a voice import applies: a character sample is held
    /// to all three, while a preset or script line skips the duration window.
    struct voice_rules {
        bool check_size = false;
        bool check_duration = false;
        bool check_rate = false;
    };

    /// Moves the staged file over the target; a failed rename drops the staged
    /// copy so no temporary file is orphaned.
    /// @return True when the target now holds the staged file.
    /// @throws std::exception when the file operation fails.
    static bool commit_import(const std::string &staged,
                              const std::string &target);

    /// @throws std::bad_alloc when loading, scaling, encoding or logging
    /// allocates.
    static void import_image(import_job &job);

    /// @throws std::bad_alloc when encoding allocates.
    static void encode_voice_job(import_job &job, engine::media::clip &clip,
                                 const voice_rules &rules);

    /// @throws std::bad_alloc when decoding allocates.
    static bool decode_voice_source(const import_job &job,
                                    engine::media::clip &clip);

    static void import_voice(import_job &job);
    static void import_voice_custom(import_job &job);
    static void import_music(import_job &job);
};
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_IMPORT_CONVERSION_H
