#include "mano/engine/online/fishaudio.h"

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

#include "mano/engine/i18n/locale.h"

#include "mano/engine/online/pcm.h"

namespace mano::engine::online {

namespace {

constexpr std::string_view base_url = "https://api.fish.audio";
constexpr std::size_t voice_page_size = 100;
constexpr std::size_t voice_page_limit = 20;

http_request authorized_request(const std::string &api_key,
                                std::string_view path) {
    http_request request;
    request.url = std::string(base_url) + std::string(path);
    request.headers = {{"Authorization", "Bearer " + api_key}};
    return request;
}

nlohmann::json voice_request(const http_client &http,
                             const http_request &request,
                             const std::function<bool()> &cancelled) {
    std::string response;

    const http_result result =
        http.send(request, cancelled, [&response](std::string_view bytes) {
            response.append(bytes);
        });

    if (result.cancelled || (cancelled && cancelled())) {
        return {};
    }

    const nlohmann::json parsed =
        nlohmann::json::parse(response, nullptr, false);

    if (!result.completed || result.status < 200 || result.status >= 300 ||
        parsed.is_discarded() || !parsed.is_object()) {
        std::string reason;

        if (parsed.is_object() && parsed.contains("message") &&
            parsed["message"].is_string()) {
            reason = parsed["message"].get<std::string>();
        }

        throw std::runtime_error(i18n::format(i18n::key::fishAudioRequestFailed,
                                              result.status, reason.c_str()));
    }

    return parsed;
}

} // namespace

http_request fishaudio_tts_request(const std::string &api_key,
                                   const std::string &model,
                                   const std::string &text,
                                   const std::string &voice) {
    if (api_key.empty() || text.empty() || voice.empty() ||
        std::find(fishaudio_tts_model_ids.begin(),
                  fishaudio_tts_model_ids.end(),
                  model) == fishaudio_tts_model_ids.end()) {
        throw std::invalid_argument("invalid Fish Audio speech configuration");
    }

    http_request request = authorized_request(api_key, "/v1/tts");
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

    std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) {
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
    } catch (...) {
    }

    return delivered;
}

std::string fishaudio_client::ensure_voice(
    const std::string &api_key, const std::string &fingerprint,
    std::string_view wav_bytes, const std::function<bool()> &cancelled) const {
    const std::string title = "manotete-" + fingerprint;

    for (std::size_t page = 1; page <= voice_page_limit; ++page) {
        if (cancelled && cancelled()) {
            return {};
        }

        http_request request = authorized_request(
            api_key,
            "/model?self=true&page_size=" + std::to_string(voice_page_size) +
                "&page_number=" + std::to_string(page) + "&title=" + title);

        request.method = "GET";

        const nlohmann::json parsed =
            voice_request(impl_->http, request, cancelled);

        if (parsed.is_null()) {
            return {};
        }

        if (!parsed.contains("items") || !parsed["items"].is_array()) {
            throw std::runtime_error(
                i18n::tr(i18n::key::fishAudioVoiceMissing).data());
        }

        for (const nlohmann::json &item : parsed["items"]) {
            if (item.is_object() && item.value("title", "") == title &&
                item.value("type", "") == "tts" &&
                item.value("state", "") != "failed" && item.contains("_id") &&
                item["_id"].is_string()) {
                return item["_id"].get<std::string>();
            }
        }

        bool more = parsed["items"].size() == voice_page_size;

        if (const auto it = parsed.find("has_more");
            it != parsed.end() && it->is_boolean()) {
            more = it->get<bool>();
        }

        if (!more) {
            break;
        }

        if (page == voice_page_limit) {
            throw std::runtime_error(
                i18n::tr(i18n::key::fishAudioVoiceMissing).data());
        }
    }

    if (cancelled && cancelled()) {
        return {};
    }

    http_request request = authorized_request(api_key, "/model");

    request.form = {
        {"type", "tts", {}, {}},
        {"title", title, {}, {}},
        {"train_mode", "fast", {}, {}},
        {"visibility", "private", {}, {}},
        {"generate_sample", "false", {}, {}},
        {"voices", std::string(wav_bytes), "sample.wav", "audio/wav"}};

    const nlohmann::json parsed =
        voice_request(impl_->http, request, cancelled);

    if (parsed.is_null()) {
        return {};
    }

    if (!parsed.contains("_id") || !parsed["_id"].is_string() ||
        parsed["_id"].get_ref<const std::string &>().empty() ||
        parsed.value("state", "") == "failed") {
        throw std::runtime_error(
            i18n::tr(i18n::key::fishAudioVoiceMissing).data());
    }

    return parsed["_id"].get<std::string>();
}

} // namespace mano::engine::online
