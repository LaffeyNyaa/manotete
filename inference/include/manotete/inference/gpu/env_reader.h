#ifndef MANOTETE_INFERENCE_GPU_ENV_READER_H
#define MANOTETE_INFERENCE_GPU_ENV_READER_H

#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace manotete::inference::gpu {
/// Serialises environment lookups inside the inference dll and copies values
/// before returning them so no pointer into the environment block escapes.
class env_reader {
  public:
    static env_reader &instance();

    /// @param name Environment variable name.
    /// @return The copied value, or std::nullopt when the variable is absent.
    /// @throws std::bad_alloc when the name or value cannot be copied.
    [[nodiscard]] std::optional<std::string> read(std::string_view name);

  private:
    env_reader() = default;

    std::mutex gate_;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_ENV_READER_H
