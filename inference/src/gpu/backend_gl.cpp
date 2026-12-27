#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/gl_backend.h"

namespace manotete::inference::gpu {
constexpr backend backend_ops = {
    &gl_backend::backend_create,
    &gl_backend::backend_destroy,
    &gl_backend::buffer_create,
    &gl_backend::buffer_destroy,
    &gl_backend::buffer_upload,
    &gl_backend::buffer_download,
    &gl_backend::kernel_compile,
    &gl_backend::kernel_destroy,
    &gl_backend::kernel_binary_export,
    &gl_backend::kernel_binary_import,
    &gl_backend::dispatch,
    &gl_backend::device_lost,
    &gl_backend::adapter_total_bytes,
    &gl_backend::fingerprint,
    true,
};
} // namespace manotete::inference::gpu
