#ifndef MANOTETE_ENGINE_ONLINE_CHAT_CLIENT_H
#define MANOTETE_ENGINE_ONLINE_CHAT_CLIENT_H

#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include "manotete/engine/online/chat.h"

namespace manotete::engine::online {
/** Client for the OpenAI-compatible chat-completion providers the computer
    players talk to. */
class chat_client {
  public:
    chat_client();

    ~chat_client();
    chat_client(const chat_client &) = delete;
    chat_client &operator=(const chat_client &) = delete;
    chat_client(chat_client &&) = delete;
    chat_client &operator=(chat_client &&) = delete;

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
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_CHAT_CLIENT_H
