#include "manotete/engine/online/fishaudio.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/pcm.h"

namespace manotete::engine::online {

http_request fishaudio_tts_request(const std::string &api_key,
                                   const std::string &model,
                                   const std::string &text,
                                   const std::string &voice) {
    if (api_key.empty() || text.empty() || voice.empty() ||
        std::ranges::find(fishaudio_tts_model_ids, model) ==
            fishaudio_tts_model_ids.end()) {
        throw std::invalid_argument("invalid Fish Audio speech configuration");
    }

    http_request request;
    request.url = "https://api.fish.audio/v1/tts";
    request.headers = {{"Authorization", "Bearer " + api_key}};
    request.headers.emplace_back("Content-Type", "application/json");
    request.headers.emplace_back("model", model);

    const nlohmann::json body = {{"text", text},
                                 {"reference_id", voice},
                                 {"format", "pcm"},
                                 {"sample_rate", fishaudio_sample_rate},
                                 {"latency", "balanced"}};

    request.body = body.dump();
    return request;
}

bool fishaudio_audio_response(const http_response &response) {
    if (response.status < 200 || response.status >= 300) {
        return false;
    }

    std::string type = response.content_type;

    std::ranges::transform(type, type.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    const std::size_t parameters = type.find(';');
    type.resize(parameters == std::string::npos ? type.size() : parameters);

    return type == "audio/pcm" || type == "audio/raw" ||
           type == "application/octet-stream";
}

struct fishaudio_client::impl {
    http_client http;
};

fishaudio_client::fishaudio_client() : impl_(std::make_unique<impl>()) {}
fishaudio_client::~fishaudio_client() = default;

bool fishaudio_client::tts_stream(
    const std::string &api_key, const std::string &model,
    const std::string &text, const std::string &voice,
    const std::function<bool()> &cancelled,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) const {
    bool delivered = false;

    try {
        if (cancelled && cancelled()) {
            return false;
        }

        bool audio = false;
        pcm16_state decoder;

        const http_request request =
            fishaudio_tts_request(api_key, model, text, voice);

        impl_->http.send(
            request, cancelled,
            [&](std::string_view bytes) {
                if (!audio || (cancelled && cancelled())) {
                    return;
                }

                const std::vector<std::int16_t> samples =
                    pcm16_feed(decoder, bytes);

                if (!samples.empty()) {
                    on_chunk(samples.data(), samples.size(),
                             fishaudio_sample_rate);

                    delivered = true;
                }
            },

            [&](const http_response &response) {
                audio = fishaudio_audio_response(response);
            });
    } catch (const std::exception &error) {
        core::log_warning(i18n::key::logUnexpectedError, error.what());
    } catch (...) {
        core::log_warning(i18n::key::logUnexpectedErrorUnknown);
    }

    return delivered;
}

} // namespace manotete::engine::online
