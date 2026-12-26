#include "manotete/engine/online/dashscope.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/term.h"
#include "manotete/engine/online/base64.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/response_json.h"
#include "manotete/engine/online/sse.h"
#include "manotete/engine/online/tokenhub_client.h"
#include "manotete/engine/platform/env.h"

namespace manotete::engine::online {
std::string resolve_api_key(const api_key_source &source) {
    const std::string_view provider = source.provider;
    const std::string_view key = source.key;

    if (!key.empty()) {
        return std::string(key);
    }

    if (provider == tokenhub_provider_id) {
        return platform::env::read_env("TOKENHUB_API_KEY")
            .value_or(std::string());
    }

    if (provider == fishaudio_provider_id) {
        return platform::env::read_env("FISH_API_KEY").value_or(std::string());
    }

    if (provider == deepseek_provider_id) {
        return platform::env::read_env("DEEPSEEK_API_KEY")
            .value_or(std::string());
    }

    if (!provider.empty() && provider != dashscope_provider_id) {
        return {};
    }

    return platform::env::read_env("DASHSCOPE_API_KEY").value_or(std::string());
}

namespace {
/// The provider's base address and the paths of its services, as views because
/// a request only ever reads the pair it picked.
constexpr std::string_view base_url = "https://maas.qianwenaiapi.com";

constexpr std::string_view tts_path =
    "/api/v1/services/audio/tts/SpeechSynthesizer";

constexpr std::string_view translation_path =
    "/api/v1/services/aigc/text-generation/generation";

constexpr std::string_view customization_path =
    "/api/v1/services/audio/tts/customization";

constexpr std::string_view enrollment_model = "voice-enrollment";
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

// A streamed speech call outlives any total timeout, so a stall window shorter
// than the non-streaming default bounds a dead provider without cutting a long
// utterance short.
constexpr long tts_stall_timeout_seconds = 30;

/// @throws nlohmann::json::exception on failure.
std::string message_of(const nlohmann::json &body) {
    if (body.contains("message") && body.at("message").is_string()) {
        return body.at("message").get<std::string>();
    }

    if (!body.contains("output") || !body.at("output").is_object()) {
        return {};
    }

    const nlohmann::json &output = body.at("output");

    if (output.contains("message") && output.at("message").is_string()) {
        return output.at("message").get<std::string>();
    }

    if (!output.contains("error")) {
        return {};
    }

    const nlohmann::json &error = output.at("error");

    if (error.is_string()) {
        return error.get<std::string>();
    }

    if (error.is_object() && error.contains("message") &&
        error.at("message").is_string()) {
        return error.at("message").get<std::string>();
    }

    return {};
}

/// The service-reported failure text, absent when the body carries no error
/// marker.
/// @throws nlohmann::json::exception on failure.
std::optional<std::string> service_failure(const nlohmann::json &body) {
    if (body.contains("code")) {
        return message_of(body);
    }

    if (!body.contains("output") || !body.at("output").is_object()) {
        return std::nullopt;
    }

    const nlohmann::json &output = body.at("output");

    if (output.contains("success") && output.at("success").is_boolean() &&
        !output.at("success").get<bool>()) {
        return message_of(body);
    }

    if (output.contains("error")) {
        return message_of(body);
    }

    return std::nullopt;
}

bool supported_language_hint(const std::string &hint) {
    return !hint.empty() &&
           std::ranges::find(dashscope_tts_language_hints, hint) !=
               dashscope_tts_language_hints.end();
}

/// @throws nlohmann::json::exception on failure.
void assign_string_field(const nlohmann::json &object, std::string_view key,
                         std::string &out) {
    // nlohmann's key lookups take std::string, not a view.
    const std::string name{key};

    if (object.contains(name) && object.at(name).is_string()) {
        out = object.at(name).get<std::string>();
    }
}

/// @throws nlohmann::json::exception on failure.
dashscope_voice_entry voice_entry_of(const nlohmann::json &item) {
    dashscope_voice_entry entry;

    assign_string_field(item, "voice_id", entry.voice_id);

    assign_string_field(item, "target_model", entry.target_model);

    assign_string_field(item, "status", entry.status);

    return entry;
}

/// @throws nlohmann::json::exception on failure.
nlohmann::json translation_terms(const core::term *terms,
                                 std::size_t term_count) {
    nlohmann::json term_list = nlohmann::json::array();
    const std::span term_view{terms, term_count};

    for (const auto &term : term_view) {
        nlohmann::json term_item;
        term_item.update({{"source", term.source}});
        term_item.update({{"target", term.target}});
        term_list.push_back(std::move(term_item));
    }

    return term_list;
}

/// @throws nlohmann::json::exception on failure.
nlohmann::json translation_request_body(const translation_call &call,
                                        const core::term *terms,
                                        std::size_t term_count) {
    nlohmann::json message;
    message.update({{"role", "user"}});
    message.update({{"content", call.text}});

    nlohmann::json input;
    input.update({{"messages", nlohmann::json::array({message})}});

    nlohmann::json options;
    options.update({{"source_lang", "auto"}});
    options.update({{"target_lang", call.target_language}});

    if (terms != nullptr && term_count > 0) {
        options.update({{"terms", translation_terms(terms, term_count)}});
    }

    nlohmann::json parameters;
    parameters.update({{"translation_options", std::move(options)}});
    parameters.update({{"result_format", "message"}});

    nlohmann::json body;
    body.update({{"model", call.model}});
    body.update({{"input", std::move(input)}});
    body.update({{"parameters", std::move(parameters)}});
    return body;
}
} // namespace

http_request dashscope_tts_request(const dashscope_speech &speech) {
    nlohmann::json body;
    body.update({{"model", speech.model}});

    nlohmann::json input;
    input.update({{"text", speech.text}});
    input.update({{"voice", speech.voice}});
    input.update({{"format", "pcm"}});
    input.update({{"sample_rate", tts_sample_rate}});
    input.update({{"volume", tts_volume}});

    if (!speech.instruction.empty()) {
        input.update({{"instruction", speech.instruction}});
    }

    if (supported_language_hint(speech.language_hint)) {
        const auto hints = nlohmann::json::array({speech.language_hint});
        input.update({{"language_hints", hints}});
    }

    body.update({{"input", std::move(input)}});

    http_request request = request_detail::json_request(
        {.base_url = base_url, .path = tts_path}, speech.api_key, body, true);

    // A streaming call must not carry a total timeout, which would cut a long
    // utterance short; the low-speed watchdog bounds a stalled stream instead,
    // and this shorter window recognises a dead provider sooner.
    request.stall_timeout_seconds = tts_stall_timeout_seconds;

    return request;
}

struct dashscope_client::impl {
    /// Accumulates the decoded PCM of one streamed TTS response across events,
    /// so the per-event branch ladder lives outside the callback that drives
    /// it.
    struct tts_relay {
        std::vector<std::int16_t> samples;
        std::string decoded;
        pcm16_state pcm;
        bool aborted = false;
        bool any_samples = false;

        void
        handle_event(const sse_event &event,
                     const std::function<void(const std::int16_t *, std::size_t,
                                              std::uint32_t)> &on_chunk);
    };

    /// Posts one voice-customization request and returns the parsed reply.
    /// @throws std::runtime_error when the transfer fails or the service
    /// rejects the request.
    /// @throws nlohmann::json::exception or std::bad_alloc on failure.
    [[nodiscard]] nlohmann::json
    post_customization(const std::string &api_key, nlohmann::json input) const {
        nlohmann::json body;
        body.update({{"model", enrollment_model}});
        body.update({{"input", std::move(input)}});

        std::string response;
        bool overflowed = false;

        http_request request = request_detail::json_request(
            {.base_url = base_url, .path = customization_path}, api_key, body);

        request.timeout_ms = request_detail::request_timeout_ms;

        const http_result result = http.post(
            request, [] { return false; },
            [&response, &overflowed](std::string_view bytes) {
                // `voice_list` reaches this poster once per page, so an
                // unbounded body would let a hostile endpoint multiply the cap.
                if (response.size() + bytes.size() >
                    request_detail::response_body_limit_bytes) {
                    overflowed = true;

                    throw std::runtime_error(
                        "DashScope response exceeded the body limit");
                }

                response.append(bytes);
            });

        if (overflowed) {
            throw std::runtime_error(
                "DashScope response exceeded the body limit");
        }

        if (!result.completed || result.cancelled) {
            throw std::runtime_error("DashScope request failed: " +
                                     std::string(result.error.empty()
                                                     ? "transfer incomplete"
                                                     : result.error));
        }

        const nlohmann::json parsed =
            nlohmann::json::parse(response, nullptr, false);

        if (parsed.is_discarded()) {
            throw std::runtime_error(
                "DashScope returned malformed JSON (HTTP " +
                std::to_string(result.status) + ")");
        }

        const std::optional<std::string> service_error =
            service_failure(parsed);

        const std::string message = service_error.value_or(std::string());

        if (request_detail::status_failed(result.status) ||
            service_error.has_value()) {
            throw std::runtime_error("DashScope request failed (HTTP " +
                                     std::to_string(result.status) + ")" +
                                     (message.empty() ? "" : ": " + message));
        }

        return parsed;
    }

    http_client http;
};

void dashscope_client::impl::tts_relay::handle_event(
    const sse_event &event,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) {
    const nlohmann::json parsed =
        nlohmann::json::parse(event.data, nullptr, false);

    if (parsed.is_discarded()) {
        aborted = true;
        return;
    }

    if (service_failure(parsed).has_value()) {
        aborted = true;
        return;
    }

    if (!parsed.contains("output") || !parsed.at("output").is_object()) {
        return;
    }

    const nlohmann::json &output = parsed.at("output");

    if (!output.contains("audio") || !output.at("audio").is_object()) {
        return;
    }

    const nlohmann::json &audio = output.at("audio");

    if (!audio.contains("data") || !audio.at("data").is_string()) {
        return;
    }

    const auto &audio_data = audio.at("data").get_ref<const std::string &>();

    if (audio_data.empty()) {
        return;
    }

    if (!base64::decode(audio_data, decoded)) {
        aborted = true;
        return;
    }

    samples = pcm.feed(decoded);

    if (!samples.empty()) {
        any_samples = true;
        on_chunk(samples.data(), samples.size(), tts_sample_rate);
        samples.clear();
    }
}

dashscope_client::dashscope_client() : impl_(std::make_unique<impl>()) {}

dashscope_client::~dashscope_client() = default;

bool dashscope_client::tts_stream(
    const dashscope_speech &speech, const std::function<bool()> &cancelled,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) const {
    try {
        sse_decoder decoder;
        std::vector<sse_event> events;
        impl::tts_relay relay;

        const auto on_bytes = [&](std::string_view bytes) {
            events.clear();
            decoder.feed(bytes, events);

            if (decoder.overflowed) {
                relay.aborted = true;
                return;
            }

            for (const sse_event &event : events) {
                relay.handle_event(event, on_chunk);

                if (relay.aborted) {
                    break;
                }
            }
        };

        const auto check_cancelled = [&]() -> bool {
            if (cancelled && cancelled()) {
                return true;
            }

            return relay.aborted;
        };

        const http_result result = impl_->http.post(
            dashscope_tts_request(speech), check_cancelled, on_bytes);

        if (relay.aborted || result.cancelled) {
            return false;
        }

        if (cancelled && cancelled()) {
            return false;
        }

        return relay.any_samples;
    } catch (const std::exception &error) {
        request_detail::log_unexpected(error);
        return false;
    } catch (...) {
        request_detail::log_unexpected();
        return false;
    }
}

bool dashscope_client::tts_stream(
    const std::string &api_key, const std::string &model,
    const std::string &text, const std::string &voice,
    const std::string &language_hint, const std::string &instruction,
    const std::function<bool()> &cancelled,
    const std::function<void(const std::int16_t *, std::size_t, std::uint32_t)>
        &on_chunk) const {
    return tts_stream(
        {
            .api_key = api_key,
            .model = model,
            .text = text,
            .voice = voice,
            .language_hint = language_hint,
            .instruction = instruction,
        },
        cancelled, on_chunk);
}

bool dashscope_client::translate(const translation_call &call,
                                 const core::term *terms,
                                 std::size_t term_count,
                                 const std::function<bool()> &cancelled,
                                 std::string &out_text) const {
    try {
        const std::optional<nlohmann::json> response =
            response_json::exchange_translation(
                impl_->http, {.base_url = base_url, .path = translation_path},
                /// @throws nlohmann::json::exception on failure.
                call.api_key, translation_request_body(call, terms, term_count),
                cancelled, [](const nlohmann::json &parsed) {
                    return service_failure(parsed).has_value();
                });

        if (!response) {
            return false;
        }

        const std::optional<std::string> text =
            response_json::translation_text(*response);

        if (!text) {
            return false;
        }

        out_text = *text;
        return true;
    } catch (const std::exception &error) {
        request_detail::log_unexpected(error);
        return false;
    } catch (...) {
        request_detail::log_unexpected();
        return false;
    }
}

std::string dashscope_client::voice_create(const std::string &api_key,
                                           const voice_enrollment &enrollment,
                                           std::string_view wav_bytes) const {
    nlohmann::json input;
    input.update({{"action", "create_voice"}});
    input.update({{"target_model", enrollment.target_model}});
    input.update({{"prefix", enrollment.prefix}});

    std::string audio =
        std::string("data:audio/wav;base64,") + base64_encode(wav_bytes);

    input.update({{"audio", std::move(audio)}});

    const nlohmann::json parsed =
        impl_->post_customization(api_key, std::move(input));

    if (!parsed.contains("output") || !parsed.at("output").is_object() ||
        !parsed.at("output").contains("voice_id") ||
        !parsed.at("output").at("voice_id").is_string()) {
        throw std::runtime_error("DashScope returned no voice id");
    }

    return parsed.at("output").at("voice_id").get<std::string>();
}

std::vector<dashscope_voice_entry>
dashscope_client::voice_list(const std::string &api_key,
                             std::string_view prefix) const {
    std::vector<dashscope_voice_entry> entries;
    const std::string prefix_filter(prefix);

    for (std::size_t page_index = 0; page_index < voice_list_page_limit;
         ++page_index) {
        nlohmann::json input;
        input.update({{"action", "list_voice"}});
        input.update({{"prefix", prefix_filter}});
        input.update({{"page_size", voice_list_page_size}});
        input.update({{"page_index", page_index}});

        const nlohmann::json parsed =
            impl_->post_customization(api_key, std::move(input));

        if (!parsed.contains("output") || !parsed.at("output").is_object()) {
            throw std::runtime_error(
                "DashScope voice list response is missing output");
        }

        const nlohmann::json &output = parsed.at("output");

        if (output.contains("voice_list") &&
            output.at("voice_list").is_array()) {
            const nlohmann::json &voice_list = output.at("voice_list");

            std::ranges::copy(
                voice_list | std::views::filter([](const nlohmann::json &item) {
                    return item.is_object();
                }) | std::views::transform(voice_entry_of),
                std::back_inserter(entries));
        }

        bool more_pages = false;

        if (output.contains("total_count") &&
            output.at("total_count").is_number()) {
            const long long total = output.at("total_count").get<long long>();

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
                                    std::string_view voice_id) const {
    nlohmann::json input;
    input.update({{"action", "delete_voice"}});
    input.update({{"voice_id", std::string(voice_id)}});

    static_cast<void>(impl_->post_customization(api_key, std::move(input)));
}
} // namespace manotete::engine::online
