#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/gl_backend.h"

namespace manotete::inference::gpu {
constexpr backend backend_ops = {
    &detail::gl_backend::backend_create,
    &detail::gl_backend::backend_destroy,
    &detail::gl_backend::buffer_create,
    &detail::gl_backend::buffer_destroy,
    &detail::gl_backend::buffer_upload,
    &detail::gl_backend::buffer_download,
    &detail::gl_backend::kernel_compile,
    &detail::gl_backend::kernel_destroy,
    &detail::gl_backend::kernel_binary_export,
    &detail::gl_backend::kernel_binary_import,
    &detail::gl_backend::dispatch,
    &detail::gl_backend::device_lost,
    &detail::gl_backend::adapter_total_bytes,
    &detail::gl_backend::fingerprint,
    true,
};
} // namespace manotete::inference::gpu
