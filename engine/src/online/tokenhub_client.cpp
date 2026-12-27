#include "manotete/engine/online/tokenhub_client.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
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
#include "manotete/engine/online/response_json.h"

namespace manotete::engine::online {
namespace {
/// One language the TokenHub endpoint accepts as a translation target: the
/// English name the settings store and the code the request carries.
struct language_code {
    std::string_view name;
    std::string_view code;
};

/// The provider's base address and the path of its translation service, as
/// views because a request only ever reads the pair it picked.
constexpr std::string_view base_url = "https://tokenhub.tencentmaas.com";

constexpr std::string_view translation_path = "/v1/api/translations";
constexpr std::size_t reference_limit = 10;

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

/// @throws nlohmann::json::exception on failure.
bool service_error(const nlohmann::json &body) {
    return body.contains("error") && !body.at("error").is_null();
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

        const std::optional<nlohmann::json> response =
            response_json::exchange_translation(
                impl_->http, {.base_url = base_url, .path = translation_path},
                call.api_key, body, cancelled,
                [](const nlohmann::json &parsed) {
                    return service_error(parsed);
                });

        if (!response || response_json::choice_blocked(*response)) {
            return false;
        }

        const std::optional<std::string> content =
            response_json::translation_text(*response);

        if (!content.has_value() || content->empty()) {
            return false;
        }

        out_text = *content;
        return true;
    } catch (const std::exception &error) {
        request_exchange::log_unexpected(error);
        return false;
    } catch (...) {
        request_exchange::log_unexpected();
        return false;
    }
}
} // namespace manotete::engine::online
