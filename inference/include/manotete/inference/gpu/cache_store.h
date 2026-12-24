#ifndef MANOTETE_INFERENCE_GPU_CACHE_STORE_H
#define MANOTETE_INFERENCE_GPU_CACHE_STORE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::inference::gpu {
/// File-system backing store for compiled kernel binaries and its metadata.
class cache_store {
  public:
    /// @return User cache directory for shader binaries, or empty when it
    /// cannot be resolved.
    [[nodiscard]] static std::string directory();

    /// @param path Directory to create, including its parents.
    /// @return True when the directory exists afterwards.
    static bool make_directory(std::string_view path);

    /// @param path File to read.
    /// @param out_data Receives the file bytes; cleared on failure.
    /// @return True when the whole file was read.
    /// @throws std::bad_alloc when a container or string grows.
    static bool read(std::string_view path,
                     std::vector<std::uint8_t> &out_data);

    /// Writes the bytes beside the target and renames them over it, so a crash
    /// mid-write leaves the old file intact instead of a truncated one.
    /// @param path Target file path.
    /// @param data Bytes to write.
    /// @param size Number of bytes to write.
    /// @return True when the replacement succeeded.
    static bool write(std::string_view path, const void *data,
                      std::size_t size);
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_CACHE_STORE_H
