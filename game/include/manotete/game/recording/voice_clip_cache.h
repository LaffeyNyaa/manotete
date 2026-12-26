#ifndef MANOTETE_GAME_RECORDING_VOICE_CLIP_CACHE_H
#define MANOTETE_GAME_RECORDING_VOICE_CLIP_CACHE_H

#include <memory>
#include <string>

namespace manotete::engine::media {
struct clip;
} // namespace manotete::engine::media

namespace manotete::game::recording::playback_detail {
/// Decoded voice clips by file path, bounded so a replay never holds every
/// utterance of a long recording in memory.
class voice_clip_cache {
  public:
    voice_clip_cache();
    ~voice_clip_cache();

    voice_clip_cache(const voice_clip_cache &) = delete;
    voice_clip_cache &operator=(const voice_clip_cache &) = delete;
    voice_clip_cache(voice_clip_cache &&) = delete;
    voice_clip_cache &operator=(voice_clip_cache &&) = delete;

    std::shared_ptr<const engine::media::clip> find(const std::string &path);

    void insert(const std::string &path,
                std::shared_ptr<const engine::media::clip> clip);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_VOICE_CLIP_CACHE_H
