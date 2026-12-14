#include "manotete/engine/online/tokenhub.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/term.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request.h"

namespace manotete::engine::online {
namespace {
/** The provider's base address and the path of its translation service, as
    views because a request only ever reads the pair it picked. */
constexpr std::string_view base_url = "https://tokenhub.tencentmaas.com";

constexpr std::string_view translation_path = "/v1/api/translations";
constexpr std::size_t reference_limit = 10;

struct language_code {
    std::string_view name;
    std::string_view code;
};

constexpr std::array<language_code, 11> language_codes = {
    {
        {.name = "Chinese", .code = "zh"},
        {.name = "English", .code = "en"},
        {.name = "German", .code = "de"},
        {.name = "Italian", .code = "it"},
        {.name = "Portuguese", .code = "pt"},
        {.name = "Spanish", .code = "es"},
        {.name = "Japanese", .code = "ja"},
        {.name = "Korean", .code = "ko"},
        {.name = "French", .code = "fr"},
        {.name = "Russian", .code = "ru"},
        {.name = "Traditional Chinese", .code = "zh-TR"},
    },
};

std::string target_code(std::string_view language) {
    const auto entry = std::ranges::find_if(
        language_codes, [language](const language_code &candidate) {
            return candidate.name == language;
        });

    if (entry == std::ranges::end(language_codes)) {
        return std::string(language);
    }

    return std::string(entry->code);
}

bool service_error(const nlohmann::json &body) {
    return body.contains("error") && !body.at("error").is_null();
}

bool read_content(const nlohmann::json &body, std::string &out_text) {
    const nlohmann::json *choices = nullptr;

    if (body.contains("choices") && body.at("choices").is_array()) {
        choices = &body.at("choices");
    } else if (body.contains("output") && body.at("output").is_object()) {
        const nlohmann::json &output = body.at("output");

        if (output.contains("text") && output.at("text").is_string()) {
            out_text = output.at("text").get<std::string>();
            return !out_text.empty();
        }

        if (output.contains("choices") && output.at("choices").is_array()) {
            choices = &output.at("choices");
        }
    }

    if (choices == nullptr || choices->empty()) {
        return false;
    }

    const nlohmann::json &choice = (*choices).at(0);

    if (choice.contains("finish_reason") &&
        choice.at("finish_reason").is_string() &&
        choice.at("finish_reason").get<std::string>() == "sensitive") {
        return false;
    }

    if (!choice.contains("message") || !choice.at("message").is_object()) {
        return false;
    }

    const nlohmann::json &reply = choice.at("message");

    if (!reply.contains("content") || !reply.at("content").is_string()) {
        return false;
    }

    out_text = reply.at("content").get<std::string>();
    return !out_text.empty();
}
} // namespace

struct tokenhub_client::impl {
    http_client http;
};

tokenhub_client::tokenhub_client() : impl_(std::make_unique<impl>()) {}

tokenhub_client::~tokenhub_client() = default;

bool tokenhub_client::translate(const translation_call &call,
                                const core::term *terms, std::size_t term_count,
                                const std::function<bool()> &cancelled,
                                std::string &out_text) const {
    try {
        nlohmann::json body;
        body.update({{"model", call.model}});
        body.update({{"text", call.text}});
        body.update({{"target", target_code(call.target_language)}});

        if (terms != nullptr && term_count > 0) {
            nlohmann::json references = nlohmann::json::array();

            const std::size_t count = std::min(term_count, reference_limit);
            const std::span term_view{terms, count};

            for (const auto &term : term_view) {
                nlohmann::json reference;
                reference.update({{"type", "term"}});
                reference.update({{"text", term.source}});
                reference.update({{"translation", term.target}});
                references.push_back(std::move(reference));
            }

            body.update({{"references", std::move(references)}});
        }

        const request_detail::json_exchange exchange =
            request_detail::exchange_json(
                impl_->http,
                request_detail::json_request(
                    {.base_url = base_url, .path = translation_path},
                    call.api_key, body),
                cancelled);

        if (!exchange.completed || service_error(exchange.body)) {
            return false;
        }

        return read_content(exchange.body, out_text);
    } catch (const std::exception &error) {
        request_detail::log_unexpected(error);
        return false;
    } catch (...) {
        request_detail::log_unexpected();
        return false;
    }
}
} // namespace manotete::engine::online
