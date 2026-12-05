#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mano::engine::online {

/** Provider id of the DeepSeek chat-completion service. */
inline constexpr std::string_view deepseek_provider_id = "deepseek";

/** One tool the model may call; `parameters_json` holds the JSON schema
    object text sent with the request. */
struct chat_tool {
    std::string name;
    std::string description;
    std::string parameters_json;
};

/** One tool call the model answered with. */
struct chat_tool_call {
    std::string id;
    std::string name;
    std::string arguments;
};

/** One conversation message in the OpenAI-compatible wire shape; role is
    "system", "user", "assistant" or "tool". */
struct chat_message {
    std::string role;
    std::string content;
    std::string tool_call_id;
    std::vector<chat_tool_call> tool_calls;
};

/** The token accounting of one completed call, taken verbatim from the
    provider's usage object. */
struct chat_usage {
    std::uint32_t prompt_tokens = 0;
    std::uint32_t completion_tokens = 0;
    std::uint32_t total_tokens = 0;
    std::uint32_t cached_tokens = 0;
    bool has_cached_tokens = false;
};

/** The result of one completed chat call. */
struct chat_result {
    std::string content;
    std::string reasoning;
    std::vector<chat_tool_call> tool_calls;
    std::string finish_reason;
    chat_usage usage;
};

/** The call configuration: provider is a provider id, model the model name,
    api_key the key (an empty key falls back to the provider's environment
    variable through resolve_api_key). `thinking` sends the thinking enable
    flag; `thinking_budget` greater than zero is sent as the thinking budget
    and zero omits it. */
struct chat_options {
    std::string provider;
    std::string model;
    std::string api_key;
    bool thinking = true;
    std::uint32_t thinking_budget = 0;
};

/** Builds the JSON request body: stream true, stream_options include_usage,
    the thinking flags, and the tools as OpenAI function tool objects whose
    parameters come from parsing `parameters_json`. */
std::string chat_request_body(const chat_options &options,
                              const std::vector<chat_message> &messages,
                              const std::vector<chat_tool> &tools);

/** Accumulates one streamed chat completion from raw SSE bytes: feed the
    bytes as they arrive and read `result()` once the stream ends. Deltas of
    reasoning and content append to the strings, tool call deltas merge by
    their `index` field (id and name replace, arguments append), the usage
    frame fills the usage, and `[DONE]` ends the stream. */
class chat_accumulator {
  public:
    chat_accumulator();

    ~chat_accumulator();

    /** Feeds raw stream bytes; a chunk boundary may fall anywhere, so a
        split inside a token or an event is safe. Throws std::runtime_error
        when a data frame reports a provider error. */
    void feed(std::string_view bytes);

    /** The result accumulated so far; complete once `done()` is true. */
    const chat_result &result() const;

    /** True once the terminating `[DONE]` frame arrived. */
    bool done() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/** Client for the OpenAI-compatible chat-completion providers the computer
    players talk to. */
class chat_client {
  public:
    chat_client();

    ~chat_client();
    chat_client(const chat_client &) = delete;
    chat_client &operator=(const chat_client &) = delete;

    /** Runs one streaming chat completion to the end and returns the result.
        Throws std::runtime_error when the provider refuses the request or the
        transport fails; the message holds the technical detail (status and a
        short body excerpt). `cancelled` is polled during the call and aborts
        it with a std::runtime_error. */
    chat_result
    complete(const chat_options &options,
             const std::vector<chat_message> &messages,
             const std::vector<chat_tool> &tools,
             const std::function<bool()> &cancelled,
             const std::function<void(std::string_view)> &on_reasoning,
             const std::function<void(std::string_view)> &on_content);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::engine::online
