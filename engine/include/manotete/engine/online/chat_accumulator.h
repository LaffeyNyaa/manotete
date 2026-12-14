#ifndef MANOTETE_ENGINE_ONLINE_CHAT_ACCUMULATOR_H
#define MANOTETE_ENGINE_ONLINE_CHAT_ACCUMULATOR_H

#include <memory>
#include <string_view>

#include "manotete/engine/online/chat.h"

namespace manotete::engine::online {
/** Accumulates one streamed chat completion from raw SSE bytes: feed the
    bytes as they arrive and read `result()` once the stream ends. Deltas of
    reasoning and content append to the strings, tool call deltas merge by
    their `index` field (id and name replace, arguments append), the usage
    frame fills the usage, and `[DONE]` ends the stream. */
class chat_accumulator {
  public:
    chat_accumulator();

    ~chat_accumulator();

    chat_accumulator(const chat_accumulator &) = delete;
    chat_accumulator &operator=(const chat_accumulator &) = delete;
    chat_accumulator(chat_accumulator &&) = delete;
    chat_accumulator &operator=(chat_accumulator &&) = delete;

    /** Feeds raw stream bytes; a chunk boundary may fall anywhere, so a
        split inside a token or an event is safe. Throws std::runtime_error
        when a data frame reports a provider error. */
    void feed(std::string_view bytes);

    /** The result accumulated so far; complete once `done()` is true. */
    [[nodiscard]] const chat_result &result() const;

    /** True once the terminating `[DONE]` frame arrived. */
    [[nodiscard]] bool done() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_CHAT_ACCUMULATOR_H
