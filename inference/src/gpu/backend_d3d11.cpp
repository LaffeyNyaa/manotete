#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/d3d11_backend.h"

namespace manotete::inference::gpu {
constexpr backend backend_ops = {
    .create = &detail::d3d11_backend::backend_create,
    .destroy = &detail::d3d11_backend::backend_destroy,
    .buffer_create = &detail::d3d11_backend::buffer_create,
    .buffer_destroy = &detail::d3d11_backend::buffer_destroy,
    .buffer_upload = &detail::d3d11_backend::buffer_upload,
    .buffer_download = &detail::d3d11_backend::buffer_download,
    .kernel_compile = &detail::d3d11_backend::kernel_compile,
    .kernel_destroy = &detail::d3d11_backend::kernel_destroy,
    .kernel_binary_export = nullptr,
    .kernel_binary_import = nullptr,
    .dispatch = &detail::d3d11_backend::dispatch,
    .device_lost = &detail::d3d11_backend::device_lost,
    .adapter_total_bytes = &detail::d3d11_backend::adapter_total_bytes,
    .fingerprint = &detail::d3d11_backend::fingerprint,
    .supports_slot_alias = false,
};
} // namespace manotete::inference::gpu
