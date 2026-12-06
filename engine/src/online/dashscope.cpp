#include "mano/engine/online/dashscope.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/inference/bridge.h"

#include "mano/engine/online/base64.h"
#include "mano/engine/online/chat.h"
#include "mano/engine/online/fishaudio.h"
#include "mano/engine/online/http.h"
#include "mano/engine/online/pcm.h"
#include "mano/engine/online/sse.h"
#include "mano/engine/online/tokenhub.h"

namespace mano::engine::online {

std::string resolve_api_key(const std::string &provider,
                            const std::string &key) {
    if (!key.empty()) {
        return key;
    }

    if (provider == tokenhub_provider_id) {
        const char *env_key = std::getenv("TOKENHUB_API_KEY");

        return env_key != nullptr ? std::string(env_key) : std::string();
    }

    if (provider == fishaudio_provider_id) {
        const char *env_key = std::getenv("FISH_API_KEY");

        return env_key != nullptr ? std::string(env_key) : std::string();
    }

    if (provider == deepseek_provider_id) {
        const char *env_key = std::getenv("DEEPSEEK_API_KEY");

        return env_key != nullptr ? std::string(env_key) : std::string();
    }

    if (!provider.empty() && provider != dashscope_provider_id) {
        return {};
    }

    const char *env_key = std::getenv("DASHSCOPE_API_KEY");

    return env_key != nullptr ? std::string(env_key) : std::string();
}

namespace {

constexpr const char *base_url = "https://maas.qianwenaiapi.com";
constexpr const char *tts_path = "/api/v1/services/audio/tts/SpeechSynthesizer";

constexpr const char *translation_path =
    "/api/v1/services/aigc/text-generation/generation";

constexpr const char *customization_path =
    "/api/v1/services/audio/tts/customization";

constexpr const char *enrollment_model = "voice-enrollment";
constexpr std::uint32_t tts_sample_rate = 48000;
// Request the loudest source level the API allows (100 vs the 50 default) so
// the downstream loudness normaliser needs far less gain. A quiet source
// forced up to the target RMS with a large gain has to be heavily peak-limited,
// which is the main reason online speech sounded distorted compared with the
// already-loud local model. Pre-loudening at the source keeps the normaliser
// gain small (~1.5-1.8x) and the audio clean.
constexpr std::uint32_t tts_volume = 100;
constexpr std::size_t voice_list_page_size = 100;
constexpr std::size_t voice_list_page_limit = 20;

std::string message_of(const nlohmann::json &body) {
    if (body.contains("message") && body["message"].is_string()) {
        return body["message"].get<std::string>();
    }

    if (!body.contains("output") || !body["output"].is_object()) {
        return {};
    }

    const nlohmann::json &output = body["output"];

    if (output.contains("message") && output["message"].is_string()) {
        return output["message"].get<std::string>();
    }

    if (!output.contains("error")) {
        return {};
    }

    const nlohmann::json &error = output["error"];

    if (error.is_string()) {
        return error.get<std::string>();
    }

    if (error.is_object() && error.contains("message") &&
        error["message"].is_string()) {
        return error["message"].get<std::string>();
    }

    return {};
}

bool service_failed(const nlohmann::json &body, std::string &out_message) {
    if (body.contains("code")) {
        out_message = message_of(body);
        return true;
    }

    if (!body.contains("output") || !body["output"].is_object()) {
        return false;
    }

    const nlohmann::json &output = body["output"];

    if (output.contains("success") && output["success"].is_boolean() &&
        !output["success"].get<bool>()) {
        out_message = message_of(body);
        return true;
    }

    if (output.contains("error")) {
        out_message = message_of(body);
        return true;
    }

    return false;
}

bool status_failed(long status) { return status < 200 || status >= 300; }

bool supported_language_hint(const std::string &hint) {
    return !hint.empty() &&
           std::find(dashscope_tts_language_hints.begin(),
                     dashscope_tts_language_hints.end(),
                     hint) != dashscope_tts_language_hints.end();
}

http_request json_request(const std::string &path, const std::string &api_key,
                          const nlohmann::json &body, bool sse) {
    http_request request;
    request.url = std::string(base_url) + path;
    request.body = body.dump();

    request.headers = {{"Authorization", "Bearer " + api_key},
                       {"Content-Type", "application/json"}};

    if (sse) {
        request.headers.emplace_back("X-DashScope-SSE", "enable");
    }

    return request;
}

nlohmann::json customization_post(const http_client &http,
                                  const std::string &api_key,
                                  nlohmann::json input) {
    nlohmann::json body;
    body["model"] = enrollment_model;
    body["input"] = std::move(input);

    std::string response;

    const http_result result = http.post(
        json_request(customization_path, api_key, body, false),
        [] { return false; },

        [&response](std::string_view bytes) { response.append(bytes); });

    if (!result.completed || result.cancelled) {
        throw std::runtime_error("DashScope request failed: " +
                                 std::string(result.error.empty()
                                                 ? "transfer incomplete"
                                                 : result.error));
    }

    const nlohmann::json parsed =
        nlohmann::json::parse(response, nullptr, false);

    if (parsed.is_discarded()) {
        throw std::runtime_error("DashScope returned malformed JSON (HTTP " +
                                 std::to_string(result.status) + ")");
    }

    std::string message;

    const bool service_error = service_failed(parsed, message);

    if (status_failed(result.status) || service_error) {
        throw std::runtime_error("DashScope request failed (HTTP " +
                                 std::to_string(result.status) + ")" +
                                 (message.empty() ? "" : ": " + message));
    }

    return parsed;
}

} // namespace

http_request dashscope_tts_request(const std::string &api_key,
                                   const std::string &model,
                                   const std::string &text,
                                   const std::string &voice,
                                   const std::string &language_hint,
                                   const std::string &instruction) {
    nlohmann::json body;
    body["model"] = model;

    nlohmann::json input;
    input["text"] = text;
    input["voice"] = voice;
    input["format"] = "pcm";
    input["sample_rate"] = tts_sample_rate;
    input["volume"] = tts_volume;

    if (!instruction.empty()) {
        input["instruction"] = instruction;
    }

    if (supported_language_hint(language_hint)) {
        input["language_hints"] = nlohmann::json::array({language_hint});
    }

    body["input"] = std::move(input);

    return json_request(tts_path, api_key, body, true);
}

struct dashscope_client::impl {
    http_client http;
};

dashscope_client::dashscope_client() : impl_(std::make_unique<impl>()) {}

dashscope_client::~dashscope_client() = default;

bool dashscope_client::tts_stream(
    const std::string &api_key, const std::string &model,
    const std::string &text, const std::string &voice,
    const std::string &language_hint, const std::string &instruction,
    const std::function<bool()> &cancelled,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) const {
    try {
        sse_decoder decoder;
        std::vector<sse_event> events;
        std::vector<std::int16_t> samples;
        std::string decoded;
        pcm16_state pcm;
        bool aborted = false;
        bool any_samples = false;

        const auto handle_event = [&](const sse_event &event) {
            const nlohmann::json parsed =
                nlohmann::json::parse(event.data, nullptr, false);

            if (parsed.is_discarded()) {
                aborted = true;
                return;
            }

            std::string failure_message;

            if (service_failed(parsed, failure_message)) {
                aborted = true;
                return;
            }

            if (!parsed.contains("output") || !parsed["output"].is_object()) {
                return;
            }

            const nlohmann::json &output = parsed["output"];

            if (!output.contains("audio") || !output["audio"].is_object()) {
                return;
            }

            const nlohmann::json &audio = output["audio"];

            if (!audio.contains("data") || !audio["data"].is_string()) {
                return;
            }

            const std::string &audio_data =
                audio["data"].get_ref<const std::string &>();

            if (audio_data.empty()) {
                return;
            }

            if (!base64_decode(audio_data, decoded)) {
                aborted = true;
                return;
            }

            samples = pcm16_feed(pcm, decoded);

            if (!samples.empty()) {
                any_samples = true;
                on_chunk(samples.data(), samples.size(), tts_sample_rate);
                samples.clear();
            }
        };

        const auto on_bytes = [&](std::string_view bytes) {
            events.clear();
            sse_feed(decoder, bytes, events);

            for (const sse_event &event : events) {
                handle_event(event);

                if (aborted) {
                    break;
                }
            }
        };

        const auto check_cancelled = [&]() -> bool {
            if (cancelled && cancelled()) {
                return true;
            }

            return aborted;
        };

        const http_result result =
            impl_->http.post(dashscope_tts_request(api_key, model, text, voice,
                                                   language_hint, instruction),
                             check_cancelled, on_bytes);

        if (aborted || result.cancelled) {
            return false;
        }

        if (cancelled && cancelled()) {
            return false;
        }

        return any_samples;
    } catch (...) {
        return false;
    }
}

bool dashscope_client::translate(
    const std::string &api_key, const std::string &model,
    const std::string &text, const std::string &target_language,
    const engine::inference::term *terms, std::size_t term_count,
    const std::function<bool()> &cancelled, std::string &out_text) const {
    try {
        nlohmann::json body;
        body["model"] = model;

        nlohmann::json message;
        message["role"] = "user";
        message["content"] = text;

        nlohmann::json input;
        input["messages"] = nlohmann::json::array({message});
        body["input"] = std::move(input);

        nlohmann::json options;
        options["source_lang"] = "auto";
        options["target_lang"] = target_language;

        if (terms != nullptr && term_count > 0) {
            nlohmann::json term_list = nlohmann::json::array();

            for (std::size_t index = 0; index < term_count; ++index) {
                nlohmann::json term_item;
                term_item["source"] = terms[index].source;
                term_item["target"] = terms[index].target;
                term_list.push_back(std::move(term_item));
            }

            options["terms"] = std::move(term_list);
        }

        nlohmann::json parameters;
        parameters["translation_options"] = std::move(options);
        parameters["result_format"] = "message";
        body["parameters"] = std::move(parameters);

        std::string response;

        const http_result result = impl_->http.post(
            json_request(translation_path, api_key, body, false), cancelled,
            [&response](std::string_view bytes) { response.append(bytes); });

        if (result.cancelled || !result.completed) {
            return false;
        }

        if (cancelled && cancelled()) {
            return false;
        }

        const nlohmann::json parsed =
            nlohmann::json::parse(response, nullptr, false);

        if (parsed.is_discarded() || status_failed(result.status)) {
            return false;
        }

        std::string failure_message;

        if (service_failed(parsed, failure_message)) {
            return false;
        }

        const nlohmann::json *choices = nullptr;

        if (parsed.contains("choices") && parsed["choices"].is_array()) {
            choices = &parsed["choices"];
        } else if (parsed.contains("output") && parsed["output"].is_object()) {
            const nlohmann::json &output = parsed["output"];

            if (output.contains("text") && output["text"].is_string()) {
                out_text = output["text"].get<std::string>();
                return true;
            }

            if (output.contains("choices") && output["choices"].is_array()) {
                choices = &output["choices"];
            }
        }

        if (choices == nullptr || choices->empty()) {
            return false;
        }

        const nlohmann::json &choice = (*choices)[0];

        if (!choice.is_object() || !choice.contains("message") ||
            !choice["message"].is_object()) {
            return false;
        }

        const nlohmann::json &reply = choice["message"];

        if (!reply.contains("content") || !reply["content"].is_string()) {
            return false;
        }

        out_text = reply["content"].get<std::string>();
        return true;
    } catch (...) {
        return false;
    }
}

std::string dashscope_client::voice_create(const std::string &api_key,
                                           const std::string &target_model,
                                           const std::string &prefix,
                                           std::string_view wav_bytes) const {
    nlohmann::json input;
    input["action"] = "create_voice";
    input["target_model"] = target_model;
    input["prefix"] = prefix;

    input["audio"] =
        std::string("data:audio/wav;base64,") + base64_encode(wav_bytes);

    const nlohmann::json parsed =
        customization_post(impl_->http, api_key, std::move(input));

    if (!parsed.contains("output") || !parsed["output"].is_object() ||
        !parsed["output"].contains("voice_id") ||
        !parsed["output"]["voice_id"].is_string()) {
        throw std::runtime_error("DashScope returned no voice id");
    }

    return parsed["output"]["voice_id"].get<std::string>();
}

std::vector<dashscope_voice_entry>
dashscope_client::voice_list(const std::string &api_key,
                             const std::string &prefix) const {
    std::vector<dashscope_voice_entry> entries;

    for (std::size_t page_index = 0; page_index < voice_list_page_limit;
         ++page_index) {
        nlohmann::json input;
        input["action"] = "list_voice";
        input["prefix"] = prefix;
        input["page_size"] = voice_list_page_size;
        input["page_index"] = page_index;

        const nlohmann::json parsed =
            customization_post(impl_->http, api_key, std::move(input));

        if (!parsed.contains("output") || !parsed["output"].is_object()) {
            throw std::runtime_error(
                "DashScope voice list response is missing output");
        }

        const nlohmann::json &output = parsed["output"];

        if (output.contains("voice_list") && output["voice_list"].is_array()) {
            for (const nlohmann::json &item : output["voice_list"]) {
                if (!item.is_object()) {
                    continue;
                }

                dashscope_voice_entry entry;

                if (item.contains("voice_id") && item["voice_id"].is_string()) {
                    entry.voice_id = item["voice_id"].get<std::string>();
                }

                if (item.contains("target_model") &&
                    item["target_model"].is_string()) {
                    entry.target_model =
                        item["target_model"].get<std::string>();
                }

                if (item.contains("status") && item["status"].is_string()) {
                    entry.status = item["status"].get<std::string>();
                }

                entries.push_back(std::move(entry));
            }
        }

        bool more_pages = false;

        if (output.contains("total_count") &&
            output["total_count"].is_number()) {
            const long long total = output["total_count"].get<long long>();

            more_pages =
                total >= 0 && entries.size() < static_cast<std::size_t>(total);
        }

        if (!more_pages) {
            break;
        }
    }

    return entries;
}

void dashscope_client::voice_delete(const std::string &api_key,
                                    const std::string &voice_id) const {
    nlohmann::json input;
    input["action"] = "delete_voice";
    input["voice_id"] = voice_id;

    customization_post(impl_->http, api_key, std::move(input));
}

} // namespace mano::engine::online
