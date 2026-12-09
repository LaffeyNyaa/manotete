#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/core/sha256.h"

namespace manotete::game::assets {

/** The voice print encoder this cache was written for; entries from another
    revision are discarded. */
inline constexpr std::uint32_t voiceprint_revision = 3;

/** How many voice prints are kept on disk at most. */
inline constexpr std::size_t voiceprint_capacity = 64;

struct voiceprint_entry {
    std::uint32_t revision = 0;
    engine::core::sha256_digest sample{};
    engine::core::sha256_digest model{};
    std::vector<float> embedding;
};

std::string voiceprint_file_name(const engine::core::sha256_digest &sample);

std::vector<std::uint8_t> voiceprint_encode(const voiceprint_entry &entry);

/** Parses a cache file; nullopt when it is not a well formed entry. */
std::optional<voiceprint_entry> voiceprint_decode(const std::uint8_t *data,
                                                  std::size_t size);

/** The files the cache holds, ordered from least to most recently used. */
struct voiceprint_index {
    std::vector<std::string> keys;
};

/** Marks `key` as the most recently used entry and returns the keys that no
    longer fit the cache, dropping them from the index. */
std::vector<std::string> voiceprint_prune(voiceprint_index &index,
                                          const std::string &key,
                                          std::size_t capacity);

/** Keeps the room's voice prints on disk so later sessions skip the encoder.
    Used from the voice worker thread only. */
class voiceprint_cache {
  public:
    /** Opens the voice print directory below the user directory. */
    explicit voiceprint_cache(const std::string &user_dir);

    ~voiceprint_cache();
    voiceprint_cache(const voiceprint_cache &) = delete;
    voiceprint_cache &operator=(const voiceprint_cache &) = delete;

    /** Reads the voice print cached for this sample and model; false when the
        cache holds nothing valid for them. */
    bool load(const engine::core::sha256_digest &sample,
              const engine::core::sha256_digest &model,
              std::vector<float> &out);

    /** Writes a voice print, replacing any older entry for the same sample. */
    void store(const engine::core::sha256_digest &sample,
               const engine::core::sha256_digest &model,
               const std::vector<float> &embedding);

    const std::string &directory() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace manotete::game::assets
