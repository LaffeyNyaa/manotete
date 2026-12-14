#ifndef MANOTETE_INFERENCE_CANCEL_H
#define MANOTETE_INFERENCE_CANCEL_H

#include <exception>

namespace manotete::inference {
/** Thrown when a model load is abandoned because the game cancelled it. */
struct cancelled_error : std::exception {
    [[nodiscard]] const char *what() const noexcept override {
        return "inference: cancelled";
    }
};

/** Signature of the cancellation check the game installs for a load. */
using cancel_callback = bool (*)(void *userdata);

/** Installs the cancellation check for the calling thread; a null callback
    makes the thread uncancellable. */
void set_cancel_callback(cancel_callback callback, void *userdata);

/** Reports whether the calling thread's check asked to cancel. */
bool cancelled();

/** Throws cancelled_error when the calling thread's check asked to cancel. */
void check_cancelled();
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_CANCEL_H
