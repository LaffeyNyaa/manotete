#ifndef MANOTETE_INFERENCE_MODEL_GGUF_STATE_H
#define MANOTETE_INFERENCE_MODEL_GGUF_STATE_H

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/gguf_reader.h"

namespace manotete::inference::model {
struct kv_entry {
    std::string key;
    gguf_value value;
};

/** The parsed container behind one gguf handle. */
struct gguf_state {
    /** The handle is always opened read-only, so a failed close loses no data
        and the stream is already released; the state also dies while an
        exception unwinds, where nothing can act on a diagnostic. */
    struct file_closer {
        void operator()(std::FILE *handle) const noexcept {
            if (handle != nullptr) {
                // This deleter is the owner that releases the handle.
                // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
                (void)fclose(handle);
            }
        }
    };

    gguf_state() = default;
    ~gguf_state() = default;

    /** The state owns one open handle and the indices built for it, and the
        loader fills it where it lives: relocating it would run the index maps'
        potentially-throwing move on a path that cannot recover, so a state
       never leaves its own storage. */
    gguf_state(const gguf_state &) = delete;

    gguf_state(gguf_state &&) = delete;
    gguf_state &operator=(const gguf_state &) = delete;
    gguf_state &operator=(gguf_state &&) = delete;

    std::unique_ptr<std::FILE, file_closer> file;
    std::uint64_t file_size = 0;
    std::uint32_t version = 0;
    std::uint64_t alignment = 0;
    std::uint64_t data_offset = 0;
    std::vector<kv_entry> kvs;
    std::vector<gguf_tensor> tensors;
    std::unordered_map<std::string, std::size_t> kv_index;
    std::unordered_map<std::string, std::size_t> tensor_index;
};

/** Parses the whole container into `state`, which only the thrower's own
    destructor may touch again when this reports failure. `path` reaches the
    C open call byte for byte, so it must be NUL-terminated: whole strings or
    literals, never slices. */
void gguf_open(gguf_state &state, std::string_view path);

const gguf_value *gguf_find_value(const gguf_state &state,
                                  std::string_view key);

void gguf_kv_read(gguf_state &state, reader &rd, std::uint64_t count);

void gguf_tensors_read(gguf_state &state, reader &rd, std::uint64_t count);

void gguf_read_tensor(const gguf_state &state, const gguf_tensor &tensor,
                      void *buffer);

std::vector<float> gguf_read_tensor_float(const gguf_state &state,
                                          const gguf_tensor &tensor);
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_STATE_H
