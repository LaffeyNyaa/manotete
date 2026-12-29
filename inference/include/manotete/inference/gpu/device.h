#ifndef MANO_INFERENCE_GPU_DEVICE_H
#define MANO_INFERENCE_GPU_DEVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/status.h"

/// A compute context on the platform's graphics device. One device serves every
/// model in the module; a caller creates it once and releases it after the
/// models that borrow it, because their buffers live in it.
typedef struct mano_device mano_device_t;

/// Opens the fastest available device and compiles nothing yet.
/// @return The device, or NULL when the platform has none or it cannot be
/// created.
mano_device_t *mano_device_create(void);

/// Releases every buffer the device still holds and closes it; NULL is a
/// no-op.
void mano_device_destroy(mano_device_t *device);

/// @return True once the device or its context is gone, so no further work can
/// run.
bool mano_device_lost(const mano_device_t *device);

/// Compiles every embedded kernel once; later calls return immediately.
/// @param out Ready Receives true when every kernel compiled.
/// @return OK, or ERR_STATE when the device is lost or a kernel fails to build.
mano_status_t mano_device_prewarm(mano_device_t *device, bool *out_ready);

/// Creates a buffer of `bytes` bytes, padded up to a 16 byte multiple.
/// @param kind Whether the buffer holds weights or activations.
/// @param owner Model that owns the buffer.
/// @param out_id Receives the handle when this returns OK.
/// @return OK, ERR_INVALID for a NULL argument or a zero size, or ERR_STATE
/// when the device is lost.
mano_status_t mano_device_create_buffer(mano_device_t *device, size_t bytes,
                                        mano_buffer_kind_t kind,
                                        mano_buffer_owner_t owner,
                                        mano_buffer_id_t *out_id);

/// Releases one buffer; an unknown handle is a no-op.
void mano_device_destroy_buffer(mano_device_t *device, mano_buffer_id_t id);

/// Releases every buffer one owner holds, which is how a model detaches
/// without tracking its handles one by one.
void mano_device_destroy_owned(mano_device_t *device,
                               mano_buffer_owner_t owner);

/// Copies host bytes into a buffer.
/// @param offset Byte offset in the buffer, which must be a multiple of four.
/// @return OK, ERR_INVALID for a NULL argument or a misaligned offset, or
/// ERR_RANGE when the run does not fit the buffer.
mano_status_t mano_device_buffer_upload(mano_device_t *device,
                                        mano_buffer_id_t id, const void *data,
                                        size_t size, size_t offset);

/// Copies buffer bytes back to the host.
/// @param offset Byte offset in the buffer, which must be a multiple of four.
/// @return OK, ERR_INVALID for a NULL argument or a misaligned offset, or
/// ERR_RANGE when the run does not fit the buffer.
mano_status_t mano_device_buffer_download(mano_device_t *device,
                                          mano_buffer_id_t id, void *data,
                                          size_t size, size_t offset);

/// Takes `bytes` bytes out of the owner's arena, a reused scratch region, and
/// returns it as a buffer handle. The arena grows on demand and is reclaimed as
/// a whole with `arena_reset`, so a pass that allocates the same shapes twice
/// pays for them once.
/// @return OK, ERR_INVALID for a NULL argument or a zero size, or ERR_ALLOC
/// when the arena cannot grow.
mano_status_t mano_device_arena_alloc(mano_device_t *device, size_t bytes,
                                      mano_buffer_owner_t owner,
                                      mano_buffer_id_t *out_id);

/// Releases every arena buffer the owner holds, in one step.
void mano_device_arena_reset(mano_device_t *device, mano_buffer_owner_t owner);

/// Runs one embedded compute kernel.
/// @param kernel_name Name of the embedded shader, which is its file stem.
/// @param groups_x Workgroup count along x.
/// @param groups_y Workgroup count along y.
/// @param groups_z Workgroup count along z.
/// @param params The parameter block the kernel reads.
/// @param bindings Buffer bindings, at most seven.
/// @param binding_count How many entries `bindings` holds.
/// @return OK, ERR_INVALID for a NULL argument, ERR_NOT_FOUND when no embedded
/// shader bears that name, or ERR_STATE when the device is lost or the
/// dispatch fails.
mano_status_t mano_device_dispatch(mano_device_t *device,
                                   const char *kernel_name,
                                   size_t kernel_name_size, uint32_t groups_x,
                                   uint32_t groups_y, uint32_t groups_z,
                                   mano_param_block_t params,
                                   const mano_binding_t *bindings,
                                   size_t binding_count);

/// @return True when a compiled kernel is still waiting to be written to the
/// on-disk shader cache.
bool mano_device_shader_cache_pending(const mano_device_t *device);

/// @return Bytes every live buffer holds, arena buffers included.
size_t mano_device_allocated_bytes(const mano_device_t *device);

/// @return Bytes the arena holds for every owner, leased or idle.
size_t mano_device_arena_allocated_bytes(const mano_device_t *device);

/// @return Total memory of the adapter the device runs on.
size_t mano_device_adapter_total_bytes(const mano_device_t *device);

#endif // MANO_INFERENCE_GPU_DEVICE_H
