#ifndef MANOTETE_INFERENCE_MODEL_FILE_CLOSER_H
#define MANOTETE_INFERENCE_MODEL_FILE_CLOSER_H

#include <cstdio>

namespace manotete::inference::model {
/// Releases a read-only FILE handle owned by the gguf container state.
class file_closer {
  public:
    void operator()(std::FILE *handle) const noexcept;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_FILE_CLOSER_H
