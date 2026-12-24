#ifndef MANOTETE_GAME_UI_VOICE_PREVIEW_H
#define MANOTETE_GAME_UI_VOICE_PREVIEW_H

#include <memory>
#include <string>

namespace manotete::engine::media {
class audio;
}

namespace manotete::game::ui {
/// One dry voice preview a screen runs: the clip decodes off the main thread
/// and sounds under a dedicated audio owner, so stopping it never cuts a voice
/// another owner started. Screens reuse it for their own audition instead of
/// writing the decode, countdown and teardown again.
class voice_preview {
  public:
    voice_preview();

    ~voice_preview();

    voice_preview(const voice_preview &) = delete;
    voice_preview &operator=(const voice_preview &) = delete;
    voice_preview(voice_preview &&) = delete;
    voice_preview &operator=(voice_preview &&) = delete;

    /// Decodes and then plays the file at `path`, which the caller resolves
    /// from the stored relative path; `source` names the item the preview
    /// belongs to, so the caller stops it once that item is no longer
    /// selected. A preview already running is stopped first.
    void play(engine::media::audio *audio, std::string source,
              std::string path);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    /// Applies a finished decode and advances the remaining play time.
    void update(float delta);

    /// Stops the audible preview and drops the pending decode.
    void stop();

    /// Whether the preview is decoding or still audible.
    [[nodiscard]] bool active() const;

    /// The item the running preview belongs to; empty while idle.
    [[nodiscard]] const std::string &source() const;

    /// Whether the last decode produced nothing playable; clears the flag.
    bool failed();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_VOICE_PREVIEW_H
