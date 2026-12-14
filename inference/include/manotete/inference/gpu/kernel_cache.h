#ifndef MANOTETE_INFERENCE_GPU_KERNEL_CACHE_H
#define MANOTETE_INFERENCE_GPU_KERNEL_CACHE_H

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "manotete/inference/gpu/backend.h"

namespace manotete::inference::gpu {
/** Compiled kernels persisted between launches, so a matching cache skips the
    shader compilation. Callers hold the device mutex; the cache stays invalid
    until its metadata names the current shader and adapter fingerprint. */
class kernel_cache {
  public:
    kernel_cache();
    ~kernel_cache();

    kernel_cache(const kernel_cache &) = delete;
    kernel_cache &operator=(const kernel_cache &) = delete;
    kernel_cache(kernel_cache &&) = delete;
    kernel_cache &operator=(kernel_cache &&) = delete;

    /** Reads the metadata and reports whether it names this fingerprint. */
    bool load(std::uint64_t fingerprint);

    /** Writes this run's kernels and metadata, making the cache valid. */
    void store(backend_state &state, std::span<const kernel> kernels,
               std::uint64_t fingerprint);

    /** Imports one cached kernel, or nullptr when the cache is not valid. */
    void *import(backend_state &state, std::string_view name);

    /** True while no matching kernel cache is available. */
    [[nodiscard]] bool pending() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_KERNEL_CACHE_H
