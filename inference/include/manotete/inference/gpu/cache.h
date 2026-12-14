#ifndef MANOTETE_INFERENCE_GPU_CACHE_H
#define MANOTETE_INFERENCE_GPU_CACHE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::inference::gpu {
/** Identity of the on-disk kernel cache; bump it when the blob layout changes,
    so stale binaries are never imported. A view keeps the tag inside the
    binary and lets every consumer read its bytes without a runtime pointer. */
inline constexpr std::string_view shader_cache_format = "manoteteinf1";

/** User directory of the compiled kernels; empty when it cannot be resolved. */
std::string cache_directory();

/** Joins a directory and a name into an owned path; the arguments are only
    read, so a caller may hand in a view over a literal. */
std::string cache_join(std::string_view directory, std::string_view name);

/** Creates the directory and its parents; false when that fails. */
bool cache_make_directory(const std::string &path);

/** Reads the whole file; false when it is missing or unreadable. */
bool cache_read(const std::string &path, std::vector<std::uint8_t> &out_data);

/** Writes the whole file, replacing it; false on any failure. */
bool cache_write(const std::string &path, const void *data, std::size_t size);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_CACHE_H
