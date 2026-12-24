#ifndef MANOTETE_INFERENCE_GPU_CACHE_H
#define MANOTETE_INFERENCE_GPU_CACHE_H

#include <cstddef>
#include <string>
#include <string_view>

namespace manotete::inference::gpu {
/// Identity of the on-disk kernel cache; bump it when the blob layout changes,
/// so stale binaries are never imported. A view keeps the tag inside the
/// binary and lets every consumer read its bytes without a runtime pointer.
inline constexpr std::string_view shader_cache_format = "manoteteinf1";

/// Joins a directory and a name into an owned path; the arguments are only
/// read, so a caller may hand in a view over a literal.
std::string cache_join(std::string_view directory, std::string_view name);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_CACHE_H
