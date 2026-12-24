#ifndef MANOTETE_INFERENCE_GPU_DEVICE_H
#define MANOTETE_INFERENCE_GPU_DEVICE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace manotete::inference::gpu {
/// Handle of a device buffer; 0 is the invalid sentinel.
using buffer_id = std::uint32_t;

/// Weight buffers are read only constants; storage buffers back activations.
enum class buffer_kind : std::uint8_t { Storage = 0, Weight = 1 };

/// Which model owns a device buffer; one device serves both models.
enum class buffer_owner : std::uint8_t { Translation = 0 };

/// 64 byte std140 parameter block submitted with every dispatch.
struct param_block {
    std::uint32_t rows;
    std::uint32_t dim;
    std::uint32_t out;
    std::uint32_t aux0;
    std::uint32_t aux1;
    std::uint32_t aux2;
    std::uint32_t aux3;
    std::uint32_t aux4;
    std::uint32_t aux5;
    std::uint32_t flags;
    std::uint32_t aux6;
    std::uint32_t aux7;
    float eps;
    float scale;
    float f0;
    float f1;
};

/// Binds a buffer to one shader binding slot from 1 to 7.
struct binding {
    std::uint32_t slot;
    buffer_id buffer;
};

/// Device compute context. The constructor throws when no device exists.
class device {
  public:
    /// @throws std::runtime_error when no device exists.
    device();

    ~device();

    device(const device &) = delete;
    device &operator=(const device &) = delete;
    device(device &&) = delete;
    device &operator=(device &&) = delete;

    /// @return Buffer id, zero padded to a 16-byte multiple.
    /// @throws std::runtime_error on failure.
    buffer_id create_buffer(std::size_t bytes, buffer_kind kind,
                            buffer_owner owner);

    void destroy_buffer(buffer_id id);

    void destroy_owned(buffer_owner owner);

    /// Copies host bytes into the buffer; offset must be a multiple of four.
    /// @throws std::invalid_argument or std::runtime_error on failure.
    void buffer_upload(buffer_id id, std::span<const std::byte> data,
                       std::size_t offset);

    void buffer_download(buffer_id id, std::span<std::byte> data,
                         std::size_t offset);

    buffer_id arena_alloc(std::size_t bytes, buffer_owner owner);

    void arena_reset(buffer_owner owner);

    void dispatch(std::string_view kernel_name, std::uint32_t groups_x,
                  std::uint32_t groups_y, std::uint32_t groups_z,
                  const param_block &params, std::span<const binding> bindings);

    [[nodiscard]] bool shader_cache_pending() const;

    /// @return True once the device or context is gone; no further work can
    /// run.
    [[nodiscard]] bool lost() const;

    /// Compiles every embedded kernel once; later calls return immediately.
    bool prewarm();

    [[nodiscard]] std::size_t allocated_bytes() const;

    /// @return Bytes held by arena buffers, leased or idle.
    [[nodiscard]] std::size_t arena_allocated_bytes() const;

    [[nodiscard]] std::size_t adapter_total_bytes() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_DEVICE_H
