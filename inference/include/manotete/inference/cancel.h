#ifndef MANOTETE_INFERENCE_CANCEL_H
#define MANOTETE_INFERENCE_CANCEL_H

#include <exception>

namespace manotete::inference {
/// Thrown when a model load is abandoned because the game cancelled it.
struct cancelled_error : std::exception {
    [[nodiscard]] const char *what() const noexcept override {
        return "inference: cancelled";
    }
};

/// Signature of the cancellation check the game installs for a load.
using cancel_callback = bool (*)(void *userdata);
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_CANCEL_H
