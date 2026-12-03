#include "mano/engine/online/tokenhub.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "mano/engine/online/http.h"

namespace mano::engine::online {

namespace {

constexpr const char *base_url = "https://tokenhub.tencentmaas.com";
constexpr const char *translation_path = "/v1/api/translations";
constexpr std::size_t reference_limit = 10;

bool status_failed(long status) { return status < 200 || status >= 300; }

struct language_code {
    std::string_view name;
    std::string_view code;
};

constexpr language_code language_codes[] = {
    {"Chinese", "zh"},
    {"English", "en"},
    {"German", "de"},
    {"Italian", "it"},
    {"Portuguese", "pt"},
    {"Spanish", "es"},
    {"Japanese", "ja"},
    {"Korean", "ko"},
    {"French", "fr"},
    {"Russian", "ru"},
    {"Traditional Chinese", "zh-TR"},
};

std::string target_code(std::string_view language) {
    for (const language_code &entry : language_codes) {
        if (entry.name == language) {
            return std::string(entry.code);
        }
    }

    return std::string(language);
}

http_request json_request(const std::string &api_key,
                          const nlohmann::json &body) {
    http_request request;
    request.url = std::string(base_url) + translation_path;
    request.body = body.dump();

    request.headers = {{"Authorization", "Bearer " + api_key},
                       {"Content-Type", "application/json"}};

    return request;
}

bool service_error(const nlohmann::json &body) {
    return body.contains("error") && !body["error"].is_null();
}

bool read_content(const nlohmann::json &body, std::string &out_text) {
    const nlohmann::json *choices = nullptr;

    if (body.contains("choices") && body["choices"].is_array()) {
        choices = &body["choices"];
    } else if (body.contains("output") && body["output"].is_object()) {
        const nlohmann::json &output = body["output"];

        if (output.contains("text") && output["text"].is_string()) {
            out_text = output["text"].get<std::string>();
            return !out_text.empty();
        }

        if (output.contains("choices") && output["choices"].is_array()) {
            choices = &output["choices"];
        }
    }

    if (choices == nullptr || choices->empty()) {
        return false;
    }

    const nlohmann::json &choice = (*choices)[0];

    if (choice.contains("finish_reason") &&
        choice["finish_reason"].is_string() &&
        choice["finish_reason"].get<std::string>() == "sensitive") {
        return false;
    }

    if (!choice.contains("message") || !choice["message"].is_object()) {
        return false;
    }

    const nlohmann::json &reply = choice["message"];

    if (!reply.contains("content") || !reply["content"].is_string()) {
        return false;
    }

    out_text = reply["content"].get<std::string>();
    return !out_text.empty();
}

} // namespace

struct tokenhub_client::impl {
    http_client http;
};

tokenhub_client::tokenhub_client() : impl_(std::make_unique<impl>()) {}

tokenhub_client::~tokenhub_client() = default;

bool tokenhub_client::translate(
    const std::string &api_key, const std::string &model,
    const std::string &text, const std::string &target_language,
    const engine::inference::term *terms, std::size_t term_count,
    const std::function<bool()> &cancelled, std::string &out_text) const {
    try {
        nlohmann::json body;
        body["model"] = model;
        body["text"] = text;
        body["target"] = target_code(target_language);

        if (terms != nullptr && term_count > 0) {
            nlohmann::json references = nlohmann::json::array();

            const std::size_t count =
                term_count < reference_limit ? term_count : reference_limit;

            for (std::size_t index = 0; index < count; ++index) {
                nlohmann::json reference;
                reference["type"] = "term";
                reference["text"] = terms[index].source;
                reference["translation"] = terms[index].target;
                references.push_back(std::move(reference));
            }

            body["references"] = std::move(references);
        }

        std::string response;

        const http_result result = impl_->http.post(
            json_request(api_key, body), cancelled,
            [&response](std::string_view bytes) { response.append(bytes); });

        if (result.cancelled || !result.completed) {
            return false;
        }

        if (cancelled && cancelled()) {
            return false;
        }

        const nlohmann::json parsed =
            nlohmann::json::parse(response, nullptr, false);

        if (parsed.is_discarded() || status_failed(result.status) ||
            service_error(parsed)) {
            return false;
        }

        return read_content(parsed, out_text);
    } catch (...) {
        return false;
    }
}

} // namespace mano::engine::online
