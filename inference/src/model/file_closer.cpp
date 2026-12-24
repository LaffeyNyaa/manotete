#include "manotete/inference/model/file_closer.h"

namespace manotete::inference::model {
void file_closer::operator()(std::FILE *handle) const noexcept {
    if (handle != nullptr) {
        // This deleter is the owner that releases the handle.
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
        (void)fclose(handle);
    }
}
} // namespace manotete::inference::model
