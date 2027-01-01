#include "manotete/inference/gpu/device.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/inference/api_types.h"
#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/cache.h"
#include "manotete/inference/gpu/kernel_cache.h"
#include "manotete/inference/gpu/shader.h"
#include "manotete/inference/log_sink.h"

_Static_assert(sizeof(mano_param_block_t) == 64U,
               "params block must match the std140 shader layout");

#define MANO_INFER_MAX_BINDING_SLOT 7U

struct mano_device {
    mtx_t mutex;
    mano_infer_backend_state_t state;
    mano_infer_buffer_t *buffers;
    size_t buffer_count;
    size_t buffer_capacity;
    size_t *arena_slots;
    size_t arena_slot_count;
    size_t arena_slot_capacity;
    mano_infer_kernel_t *kernels;
    size_t kernel_count;
    size_t kernel_capacity;
    mano_infer_kernel_cache_t *cache;
    uint8_t *scratch;
    size_t scratch_capacity;
    size_t allocated_bytes;
    size_t arena_bytes;
    bool lost;
    bool prewarmed;
};

static void report_arena_overflow(size_t bytes, size_t used, size_t capacity) {
    mano_log_sink_record_values(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                                MANO_LOG_STAGE_ARENA_OVERFLOW, (int64_t)bytes,
                                (int64_t)used, (int64_t)capacity);
}

static void note_failure(struct mano_device *device) {
    if (!device->lost && mano_infer_backend_ops.device_lost != NULL &&
        mano_infer_backend_ops.device_lost(&device->state)) {
        device->lost = true;

        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                             MANO_LOG_STAGE_DEVICE_LOST);
    }
}

static uint64_t device_fingerprint(struct mano_device *device) {
    uint64_t value = 0xcbf29ce484222325ULL;

    value = mano_infer_gpu_hash((mano_infer_hash_input_t){
        MANO_INFER_SHADER_CACHE_FORMAT,
        sizeof(MANO_INFER_SHADER_CACHE_FORMAT) - 1U, value});

    const size_t count = mano_shader_count();

    for (size_t i = 0U; i < count; ++i) {
        const mano_gpu_shader_t *entry = mano_shader_at(i);

        if (entry == NULL) {
            continue;
        }

        value = mano_infer_gpu_hash(
            (mano_infer_hash_input_t){entry->name, entry->name_size, value});

        value = mano_infer_gpu_hash(
            (mano_infer_hash_input_t){entry->data, entry->size, value});
    }

    if (mano_infer_backend_ops.fingerprint != NULL) {
        mano_infer_backend_ops.fingerprint(&device->state, &value);
    }

    return value;
}

static mano_status_t grow_array(void **items, size_t *capacity, size_t required,
                                size_t element_size) {
    if (required <= *capacity) {
        return MANO_OK;
    }

    size_t next = *capacity == 0U ? 8U : *capacity;

    while (next < required) {
        if (next > SIZE_MAX / 2U) {
            return MANO_ERR_RANGE;
        }

        next *= 2U;
    }

    if (next > SIZE_MAX / element_size) {
        return MANO_ERR_RANGE;
    }

    void *grown = realloc(*items, next * element_size);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    *items = grown;
    *capacity = next;
    return MANO_OK;
}

static mano_status_t ensure_buffers(struct mano_device *device,
                                    size_t required) {
    return grow_array((void **)&device->buffers, &device->buffer_capacity,
                      required, sizeof(*device->buffers));
}

static mano_status_t ensure_arena_slots(struct mano_device *device,
                                        size_t required) {
    return grow_array((void **)&device->arena_slots,
                      &device->arena_slot_capacity, required,
                      sizeof(*device->arena_slots));
}

static mano_status_t ensure_kernels(struct mano_device *device,
                                    size_t required) {
    return grow_array((void **)&device->kernels, &device->kernel_capacity,
                      required, sizeof(*device->kernels));
}

static mano_status_t ensure_scratch(struct mano_device *device, size_t bytes) {
    if (bytes <= device->scratch_capacity) {
        return MANO_OK;
    }

    uint8_t *grown = realloc(device->scratch, bytes);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    device->scratch = grown;
    device->scratch_capacity = bytes;
    return MANO_OK;
}

static void remove_arena_slot(struct mano_device *device, size_t slot) {
    for (size_t i = 0U; i < device->arena_slot_count; ++i) {
        if (device->arena_slots[i] != slot) {
            continue;
        }

        memmove(device->arena_slots + i, device->arena_slots + i + 1U,
                (device->arena_slot_count - i - 1U) *
                    sizeof(*device->arena_slots));

        --device->arena_slot_count;
        return;
    }
}

static void release_buffer(struct mano_device *device, size_t slot) {
    mano_infer_buffer_t *record = &device->buffers[slot];

    if (!record->alive) {
        return;
    }

    mano_infer_backend_ops.buffer_destroy(&device->state, record);
    record->alive = false;
    record->backend = NULL;
    device->allocated_bytes -= record->bytes;

    if (record->arena) {
        device->arena_bytes -= record->bytes;
        remove_arena_slot(device, slot);
    }
}

static mano_infer_buffer_t *find_buffer(struct mano_device *device,
                                        mano_buffer_id_t id) {
    if (id == 0U || (size_t)id > device->buffer_count) {
        return NULL;
    }

    mano_infer_buffer_t *record = &device->buffers[(size_t)id - 1U];
    return record->alive ? record : NULL;
}

static mano_buffer_id_t buffer_new(struct mano_device *device, size_t bytes,
                                   mano_buffer_kind_t kind, bool arena,
                                   bool leased, uint32_t owner) {
    if (bytes == 0U || bytes > SIZE_MAX - 15U) {
        return 0U;
    }

    const size_t aligned = (bytes + 15U) & ~(size_t)15U;
    size_t slot = device->buffer_count;

    for (size_t i = 0U; i < device->buffer_count; ++i) {
        if (!device->buffers[i].alive) {
            slot = i;
            break;
        }
    }

    const bool appended = slot == device->buffer_count;

    if (ensure_buffers(device, device->buffer_count + 1U) != MANO_OK) {
        return 0U;
    }

    if (!appended) {
        remove_arena_slot(device, slot);
    }

    mano_infer_buffer_t *record = &device->buffers[slot];
    memset(record, 0, sizeof(*record));
    record->id = (mano_buffer_id_t)(slot + 1U);
    record->bytes = aligned;
    record->weight = kind == MANO_BUFFER_KIND_WEIGHT;
    record->arena = arena;
    record->leased = leased;
    record->alive = true;
    record->owner = owner;

    if (mano_infer_backend_ops.buffer_create(&device->state, record) !=
        MANO_OK) {
        record->alive = false;
        record->id = 0U;

        if (appended) {
            --device->buffer_count;
        }

        return 0U;
    }

    if (arena &&
        ensure_arena_slots(device, device->arena_slot_count + 1U) != MANO_OK) {
        mano_infer_backend_ops.buffer_destroy(&device->state, record);
        record->alive = false;
        record->id = 0U;

        if (appended) {
            --device->buffer_count;
        }

        return 0U;
    }

    if (appended) {
        ++device->buffer_count;
    }

    if (arena) {
        device->arena_slots[device->arena_slot_count++] = slot;
        device->arena_bytes += record->bytes;
    }

    device->allocated_bytes += record->bytes;
    return record->id;
}

static size_t kernel_index(struct mano_device *device, const char *name,
                           size_t name_size) {
    for (size_t i = 0U; i < device->kernel_count; ++i) {
        const mano_infer_kernel_t *entry = &device->kernels[i];

        if (entry->shader != NULL && entry->shader->name_size == name_size &&
            memcmp(entry->shader->name, name, name_size) == 0) {
            return i;
        }
    }

    return SIZE_MAX;
}

static mano_infer_kernel_t *kernel_get(struct mano_device *device,
                                       const mano_gpu_shader_t *shader) {
    if (shader == NULL) {
        return NULL;
    }

    const size_t existing =
        kernel_index(device, shader->name, shader->name_size);

    if (existing != SIZE_MAX) {
        return &device->kernels[existing];
    }

    void *backend_kernel = mano_infer_kernel_cache_import(
        device->cache, &device->state, shader->name);

    const bool from_cache = backend_kernel != NULL;

    if (backend_kernel == NULL &&
        mano_infer_backend_ops.kernel_compile(&device->state, shader->data,
                                              shader->size,
                                              &backend_kernel) != MANO_OK) {
        return NULL;
    }

    if (ensure_kernels(device, device->kernel_count + 1U) != MANO_OK) {
        mano_infer_backend_ops.kernel_destroy(&device->state, backend_kernel);
        return NULL;
    }

    mano_infer_kernel_t *entry = &device->kernels[device->kernel_count++];
    entry->shader = shader;
    entry->backend = backend_kernel;
    entry->from_cache = from_cache;
    return entry;
}

mano_device_t *mano_device_create(void) {
    struct mano_device *device = calloc(1U, sizeof(*device));

    if (device == NULL) {
        return NULL;
    }

    if (mtx_init(&device->mutex, mtx_plain) != thrd_success) {
        free(device);
        return NULL;
    }

    device->cache = mano_infer_kernel_cache_create();

    if (device->cache == NULL || mano_infer_backend_ops.create == NULL ||
        mano_infer_backend_ops.create(&device->state) != MANO_OK) {
        mano_infer_kernel_cache_destroy(device->cache);
        (void)mtx_destroy(&device->mutex);
        free(device);
        return NULL;
    }

    (void)mano_infer_kernel_cache_load(device->cache,
                                       device_fingerprint(device));

    return device;
}

void mano_device_destroy(mano_device_t *device) {
    if (device == NULL) {
        return;
    }

    (void)mtx_lock(&device->mutex);

    for (size_t i = 0U; i < device->buffer_count; ++i) {
        if (device->buffers[i].alive) {
            release_buffer(device, i);
        }
    }

    for (size_t i = 0U; i < device->kernel_count; ++i) {
        mano_infer_backend_ops.kernel_destroy(&device->state,
                                              device->kernels[i].backend);
    }

    mano_infer_backend_ops.destroy(&device->state);

    (void)mtx_unlock(&device->mutex);
    (void)mtx_destroy(&device->mutex);
    mano_infer_kernel_cache_destroy(device->cache);
    free(device->buffers);
    free(device->arena_slots);
    free(device->kernels);
    free(device->scratch);
    free(device);
}

bool mano_device_lost(const mano_device_t *device) {
    if (device == NULL) {
        return true;
    }

    struct mano_device *mutable_device = (struct mano_device *)device;
    (void)mtx_lock(&mutable_device->mutex);
    const bool lost = mutable_device->lost;
    (void)mtx_unlock(&mutable_device->mutex);
    return lost;
}

mano_status_t mano_device_prewarm(mano_device_t *device, bool *out_ready) {
    if (device == NULL || out_ready == NULL) {
        return MANO_ERR_INVALID;
    }

    *out_ready = false;
    (void)mtx_lock(&device->mutex);

    if (device->lost) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    if (device->prewarmed) {
        *out_ready = true;
        (void)mtx_unlock(&device->mutex);
        return MANO_OK;
    }

    const size_t count = mano_shader_count();
    bool ok = true;

    for (size_t i = 0U; i < count; ++i) {
        if (kernel_get(device, mano_shader_at(i)) == NULL) {
            ok = false;
            break;
        }
    }

    if (!ok) {
        note_failure(device);
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    mano_infer_kernel_cache_store(device->cache, &device->state,
                                  device->kernels, device->kernel_count,
                                  device_fingerprint(device));

    device->prewarmed = true;
    *out_ready = true;
    (void)mtx_unlock(&device->mutex);
    return MANO_OK;
}

mano_status_t mano_device_create_buffer(mano_device_t *device, size_t bytes,
                                        mano_buffer_kind_t kind,
                                        mano_buffer_owner_t owner,
                                        mano_buffer_id_t *out_id) {
    if (device == NULL || out_id == NULL || bytes == 0U) {
        return MANO_ERR_INVALID;
    }

    *out_id = 0U;
    (void)mtx_lock(&device->mutex);

    if (device->lost) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    const mano_buffer_id_t id =
        buffer_new(device, bytes, kind, false, false, (uint32_t)owner);

    note_failure(device);
    const bool lost = device->lost;
    (void)mtx_unlock(&device->mutex);

    if (id == 0U) {
        return lost ? MANO_ERR_STATE : MANO_ERR_ALLOC;
    }

    *out_id = id;
    return MANO_OK;
}

void mano_device_destroy_buffer(mano_device_t *device, mano_buffer_id_t id) {
    if (device == NULL) {
        return;
    }

    (void)mtx_lock(&device->mutex);
    mano_infer_buffer_t *record = find_buffer(device, id);

    if (record != NULL) {
        release_buffer(device, (size_t)id - 1U);
    }

    (void)mtx_unlock(&device->mutex);
}

void mano_device_destroy_owned(mano_device_t *device,
                               mano_buffer_owner_t owner) {
    if (device == NULL) {
        return;
    }

    (void)mtx_lock(&device->mutex);

    for (size_t i = 0U; i < device->buffer_count; ++i) {
        if (device->buffers[i].alive &&
            device->buffers[i].owner == (uint32_t)owner) {
            release_buffer(device, i);
        }
    }

    (void)mtx_unlock(&device->mutex);
}

mano_status_t mano_device_buffer_upload(mano_device_t *device,
                                        mano_buffer_id_t id, const void *data,
                                        size_t size, size_t offset) {
    if (device == NULL || data == NULL || size == 0U || offset % 4U != 0U) {
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&device->mutex);

    if (device->lost) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    mano_infer_buffer_t *record = find_buffer(device, id);

    if (record == NULL || offset > record->bytes ||
        size > record->bytes - offset) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_INVALID;
    }

    const uint8_t *bytes = data;
    mano_status_t status = MANO_ERR_STATE;

    if (size % 4U == 0U) {
        status = mano_infer_backend_ops.buffer_upload(&device->state, record,
                                                      bytes, size, offset);
    } else {
        const size_t aligned = (size + 3U) & ~(size_t)3U;

        if (ensure_scratch(device, aligned) == MANO_OK) {
            memcpy(device->scratch, bytes, size);
            memset(device->scratch + size, 0, aligned - size);

            status = mano_infer_backend_ops.buffer_upload(
                &device->state, record, device->scratch, aligned, offset);
        } else {
            status = MANO_ERR_ALLOC;
        }
    }

    note_failure(device);
    const bool lost = device->lost;
    (void)mtx_unlock(&device->mutex);

    if (status == MANO_OK) {
        return MANO_OK;
    }

    if (lost) {
        return MANO_ERR_STATE;
    }

    return status == MANO_ERR_ALLOC ? MANO_ERR_ALLOC : MANO_ERR_IO;
}

mano_status_t mano_device_buffer_download(mano_device_t *device,
                                          mano_buffer_id_t id, void *data,
                                          size_t size, size_t offset) {
    if (device == NULL || data == NULL || size == 0U || offset % 4U != 0U) {
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&device->mutex);

    if (device->lost) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    mano_infer_buffer_t *record = find_buffer(device, id);

    if (record == NULL || offset > record->bytes ||
        size > record->bytes - offset) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_INVALID;
    }

    uint8_t *bytes = data;
    const size_t aligned = (size + 3U) & ~(size_t)3U;
    mano_status_t status = MANO_ERR_ALLOC;

    if (aligned == size) {
        status = mano_infer_backend_ops.buffer_download(&device->state, record,
                                                        bytes, size, offset);
    } else if (ensure_scratch(device, aligned) == MANO_OK) {
        status = mano_infer_backend_ops.buffer_download(
            &device->state, record, device->scratch, aligned, offset);

        if (status == MANO_OK) {
            memcpy(bytes, device->scratch, size);
        }
    }

    note_failure(device);
    const bool lost = device->lost;
    (void)mtx_unlock(&device->mutex);

    if (status == MANO_OK) {
        return MANO_OK;
    }

    if (lost) {
        return MANO_ERR_STATE;
    }

    return status == MANO_ERR_ALLOC ? MANO_ERR_ALLOC : MANO_ERR_IO;
}

mano_status_t mano_device_arena_alloc(mano_device_t *device, size_t bytes,
                                      mano_buffer_owner_t owner,
                                      mano_buffer_id_t *out_id) {
    if (device == NULL || out_id == NULL || bytes == 0U) {
        return MANO_ERR_INVALID;
    }

    *out_id = 0U;
    (void)mtx_lock(&device->mutex);

    if (device->lost) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    const uint32_t wanted = (uint32_t)owner;

    for (size_t i = 0U; i < device->arena_slot_count; ++i) {
        const size_t slot = device->arena_slots[i];
        mano_infer_buffer_t *record = &device->buffers[slot];

        if (record->alive && record->arena && !record->leased &&
            record->owner == wanted && record->bytes >= bytes) {
            record->leased = true;
            *out_id = record->id;
            (void)mtx_unlock(&device->mutex);
            return MANO_OK;
        }
    }

    const mano_buffer_id_t id =
        buffer_new(device, bytes, MANO_BUFFER_KIND_STORAGE, true, true, wanted);

    if (id == 0U) {
        report_arena_overflow(bytes, device->arena_bytes,
                              device->allocated_bytes);

        note_failure(device);
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_ALLOC;
    }

    *out_id = id;
    (void)mtx_unlock(&device->mutex);
    return MANO_OK;
}

void mano_device_arena_reset(mano_device_t *device, mano_buffer_owner_t owner) {
    if (device == NULL) {
        return;
    }

    (void)mtx_lock(&device->mutex);

    for (size_t i = 0U; i < device->arena_slot_count; ++i) {
        mano_infer_buffer_t *record = &device->buffers[device->arena_slots[i]];

        if (record->alive && record->arena &&
            record->owner == (uint32_t)owner) {
            record->leased = false;
        }
    }

    (void)mtx_unlock(&device->mutex);
}

mano_status_t mano_device_dispatch(mano_device_t *device,
                                   const char *kernel_name,
                                   size_t kernel_name_size, uint32_t groups_x,
                                   uint32_t groups_y, uint32_t groups_z,
                                   mano_param_block_t params,
                                   const mano_binding_t *bindings,
                                   size_t binding_count) {
    if (device == NULL || kernel_name == NULL || kernel_name_size == 0U ||
        groups_x == 0U || groups_y == 0U || groups_z == 0U ||
        (bindings == NULL && binding_count != 0U) ||
        binding_count > MANO_INFER_MAX_BINDING_SLOT) {
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&device->mutex);

    if (device->lost) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    const mano_gpu_shader_t *shader =
        mano_shader_find(kernel_name, kernel_name_size);

    if (shader == NULL) {
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_NOT_FOUND;
    }

    mano_infer_kernel_t *entry = kernel_get(device, shader);

    if (entry == NULL) {
        note_failure(device);
        (void)mtx_unlock(&device->mutex);
        return MANO_ERR_STATE;
    }

    mano_infer_binding_ref_t refs[MANO_INFER_MAX_BINDING_SLOT];

    for (size_t i = 0U; i < binding_count; ++i) {
        const mano_binding_t *current = &bindings[i];

        if (current->slot < 1U || current->slot > MANO_INFER_MAX_BINDING_SLOT) {
            (void)mtx_unlock(&device->mutex);
            return MANO_ERR_INVALID;
        }

        mano_infer_buffer_t *bound = find_buffer(device, current->buffer);

        if (bound == NULL) {
            (void)mtx_unlock(&device->mutex);
            return MANO_ERR_INVALID;
        }

        for (size_t j = 0U; j < i; ++j) {
            if (refs[j].slot == current->slot ||
                (!mano_infer_backend_ops.supports_slot_alias &&
                 refs[j].buffer == bound)) {
                (void)mtx_unlock(&device->mutex);
                return MANO_ERR_INVALID;
            }
        }

        refs[i].slot = current->slot;
        refs[i].buffer = bound;
    }

    const mano_status_t status = mano_infer_backend_ops.dispatch(
        &device->state, entry->backend, groups_x, groups_y, groups_z, &params,
        refs, binding_count);

    note_failure(device);
    (void)mtx_unlock(&device->mutex);
    return status == MANO_OK ? MANO_OK : MANO_ERR_STATE;
}

bool mano_device_shader_cache_pending(const mano_device_t *device) {
    if (device == NULL) {
        return false;
    }

    struct mano_device *mutable_device = (struct mano_device *)device;
    (void)mtx_lock(&mutable_device->mutex);
    const bool pending = mano_infer_kernel_cache_pending(mutable_device->cache);
    (void)mtx_unlock(&mutable_device->mutex);
    return pending;
}

size_t mano_device_allocated_bytes(const mano_device_t *device) {
    if (device == NULL) {
        return 0U;
    }

    struct mano_device *mutable_device = (struct mano_device *)device;
    (void)mtx_lock(&mutable_device->mutex);
    const size_t bytes = mutable_device->allocated_bytes;
    (void)mtx_unlock(&mutable_device->mutex);
    return bytes;
}

size_t mano_device_arena_allocated_bytes(const mano_device_t *device) {
    if (device == NULL) {
        return 0U;
    }

    struct mano_device *mutable_device = (struct mano_device *)device;
    (void)mtx_lock(&mutable_device->mutex);
    const size_t bytes = mutable_device->arena_bytes;
    (void)mtx_unlock(&mutable_device->mutex);
    return bytes;
}

size_t mano_device_adapter_total_bytes(const mano_device_t *device) {
    if (device == NULL) {
        return 0U;
    }

    struct mano_device *mutable_device = (struct mano_device *)device;
    (void)mtx_lock(&mutable_device->mutex);

    const size_t bytes =
        mano_infer_backend_ops.adapter_total_bytes(&mutable_device->state);

    (void)mtx_unlock(&mutable_device->mutex);
    return bytes;
}
