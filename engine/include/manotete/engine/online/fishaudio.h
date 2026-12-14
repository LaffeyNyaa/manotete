#ifndef MANOTETE_ENGINE_ONLINE_FISHAUDIO_H
#define MANOTETE_ENGINE_ONLINE_FISHAUDIO_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/online/http.h"
#include "manotete/engine/online/online_providers.h"

namespace manotete::engine::online {
inline constexpr std::array<std::string_view, 5> fishaudio_tts_model_ids = {
    fishaudio_tts_model_id, "s2.1-pro", "s2.1-pro-free", "s2-pro", "drama-3",
};

inline constexpr std::uint32_t fishaudio_sample_rate = 44100;

/** Builds the native Fish request, keeping the synthesis model header separate
    from the speaker's reference id. */
http_request fishaudio_tts_request(const std::string &api_key,
                                   const std::string &model,
                                   const std::string &text,
                                   const std::string &voice);

/** Only a successful binary response may reach the PCM decoder. */
bool fishaudio_audio_response(const http_response &response);

/** Client for Fish speech using the shared HTTP
    transport and the same streamed PCM contract as other speech providers. */
class fishaudio_client {
  public:
    fishaudio_client();
    ~fishaudio_client();
    fishaudio_client(const fishaudio_client &) = delete;
    fishaudio_client &operator=(const fishaudio_client &) = delete;
    fishaudio_client(fishaudio_client &&) = delete;
    fishaudio_client &operator=(fishaudio_client &&) = delete;

    bool tts_stream(const std::string &api_key, const std::string &model,
                    const std::string &text, const std::string &voice,
                    const std::function<bool()> &cancelled,
                    const std::function<void(const std::int16_t *, std::size_t,
                                             std::uint32_t)> &on_chunk) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_FISHAUDIO_H
