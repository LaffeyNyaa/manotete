#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace manotete::inference::gpu {

/** Identity of the on-disk kernel cache; bump it when the blob layout changes,
    so stale binaries are never imported. */
inline constexpr const char *shader_cache_format = "manoteteinf1";

/** User directory of the compiled kernels; empty when it cannot be resolved. */
std::string cache_directory();

std::string cache_join(const std::string &directory, const std::string &name);

/** Creates the directory and its parents; false when that fails. */
bool cache_make_directory(const std::string &path);

/** Reads the whole file; false when it is missing or unreadable. */
bool cache_read(const std::string &path, std::vector<std::uint8_t> &out_data);

/** Writes the whole file, replacing it; false on any failure. */
bool cache_write(const std::string &path, const void *data, std::size_t size);

} // namespace manotete::inference::gpu
