#include "manotete/engine/online/fishaudio.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/pcm.h"
#include "manotete/engine/online/request.h"

namespace manotete::engine::online {
http_request fishaudio_tts_request(const fishaudio_speech &speech) {
    if (speech.api_key.empty() || speech.text.empty() || speech.voice.empty() ||
        std::ranges::find(fishaudio_tts_model_ids, speech.model) ==
            fishaudio_tts_model_ids.end()) {
        throw std::invalid_argument("invalid Fish Audio speech configuration");
    }

    http_request request;
    request.url = "https://api.fish.audio/v1/tts";
    request.headers = {{"Authorization", "Bearer " + speech.api_key}};
    request.headers.emplace_back("Content-Type", "application/json");
    request.headers.emplace_back("model", speech.model);

    const nlohmann::json body = {
        {"text", speech.text},   {"reference_id", speech.voice},
        {"format", "pcm"},       {"sample_rate", fishaudio_sample_rate},
        {"latency", "balanced"},
    };

    request.body = body.dump();
    // Fish Audio returns the whole clip's audio as one download that finishes
    // quickly once it starts, so a total timeout bounds a dead endpoint without
    // cutting the clip short; the watchdog alone never sees a nonzero rate to
    // compare against while the provider is still generating.
    request.timeout_ms = request_detail::request_timeout_ms;
    return request;
}

http_request fishaudio_tts_request(const std::string &api_key,
                                   const std::string &model,
                                   const std::string &text,
                                   const std::string &voice) {
    return fishaudio_tts_request({
        .api_key = api_key,
        .model = model,
        .text = text,
        .voice = voice,
    });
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
    const fishaudio_speech &speech, const std::function<bool()> &cancelled,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) const {
    bool delivered = false;

    try {
        if (cancelled && cancelled()) {
            return false;
        }

        bool audio = false;
        pcm16_state decoder;

        const http_request request = fishaudio_tts_request(speech);

        impl_->http.send(
            request, cancelled,
            [&](std::string_view bytes) {
                if (!audio || (cancelled && cancelled())) {
                    return;
                }

                const std::vector<std::int16_t> samples = decoder.feed(bytes);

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
        request_detail::log_unexpected(error);
    } catch (...) {
        request_detail::log_unexpected();
    }

    return delivered;
}

bool fishaudio_client::tts_stream(
    const std::string &api_key, const std::string &model,
    const std::string &text, const std::string &voice,
    const std::function<bool()> &cancelled,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) const {
    return tts_stream(
        {
            .api_key = api_key,
            .model = model,
            .text = text,
            .voice = voice,
        },
        cancelled, on_chunk);
}
} // namespace manotete::engine::online
