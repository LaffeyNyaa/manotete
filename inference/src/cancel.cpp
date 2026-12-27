#include "manotete/inference/cancel.h"

namespace manotete::inference {
const char *cancelled_error::what() const noexcept {
    return "inference: cancelled";
}
} // namespace manotete::inference
