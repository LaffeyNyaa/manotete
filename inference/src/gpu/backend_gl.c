#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/gl_backend.h"

const mano_infer_backend_ops_t mano_infer_backend_ops = {
    .create = mano_infer_gl_backend_create,
    .destroy = mano_infer_gl_backend_destroy,
    .buffer_create = mano_infer_gl_backend_buffer_create,
    .buffer_destroy = mano_infer_gl_backend_buffer_destroy,
    .buffer_upload = mano_infer_gl_backend_buffer_upload,
    .buffer_download = mano_infer_gl_backend_buffer_download,
    .kernel_compile = mano_infer_gl_backend_kernel_compile,
    .kernel_destroy = mano_infer_gl_backend_kernel_destroy,
    .kernel_binary_export = mano_infer_gl_backend_kernel_binary_export,
    .kernel_binary_import = mano_infer_gl_backend_kernel_binary_import,
    .dispatch = mano_infer_gl_backend_dispatch,
    .device_lost = mano_infer_gl_backend_device_lost,
    .adapter_total_bytes = mano_infer_gl_backend_adapter_total_bytes,
    .fingerprint = mano_infer_gl_backend_fingerprint,
    .supports_slot_alias = true,
};
