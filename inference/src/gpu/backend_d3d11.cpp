#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/d3d11_backend.h"

namespace manotete::inference::gpu {
constexpr backend backend_ops = {
    .create = &d3d11_backend::backend_create,
    .destroy = &d3d11_backend::backend_destroy,
    .buffer_create = &d3d11_backend::buffer_create,
    .buffer_destroy = &d3d11_backend::buffer_destroy,
    .buffer_upload = &d3d11_backend::buffer_upload,
    .buffer_download = &d3d11_backend::buffer_download,
    .kernel_compile = &d3d11_backend::kernel_compile,
    .kernel_destroy = &d3d11_backend::kernel_destroy,
    .kernel_binary_export = nullptr,
    .kernel_binary_import = nullptr,
    .dispatch = &d3d11_backend::dispatch,
    .device_lost = &d3d11_backend::device_lost,
    .adapter_total_bytes = &d3d11_backend::adapter_total_bytes,
    .fingerprint = &d3d11_backend::fingerprint,
    .supports_slot_alias = false,
};
} // namespace manotete::inference::gpu
