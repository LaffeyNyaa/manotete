#include "manotete/inference/gpu/gl_api.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include <EGL/egl.h>

typedef mano_infer_gl_uint_t (*create_shader_fn)(mano_infer_gl_enum_t);

typedef void (*shader_source_fn)(mano_infer_gl_uint_t, mano_infer_gl_sizei_t,
                                 const mano_infer_gl_char_t *const *,
                                 const mano_infer_gl_int_t *);

typedef void (*compile_shader_fn)(mano_infer_gl_uint_t);

typedef void (*get_shaderiv_fn)(mano_infer_gl_uint_t, mano_infer_gl_enum_t,
                                mano_infer_gl_int_t *);

typedef void (*get_shader_info_log_fn)(mano_infer_gl_uint_t,
                                       mano_infer_gl_sizei_t,
                                       mano_infer_gl_sizei_t *,
                                       mano_infer_gl_char_t *);

typedef void (*delete_shader_fn)(mano_infer_gl_uint_t);
typedef mano_infer_gl_uint_t (*create_program_fn)(void);
typedef void (*attach_shader_fn)(mano_infer_gl_uint_t, mano_infer_gl_uint_t);
typedef void (*link_program_fn)(mano_infer_gl_uint_t);

typedef void (*get_programiv_fn)(mano_infer_gl_uint_t, mano_infer_gl_enum_t,
                                 mano_infer_gl_int_t *);

typedef void (*get_program_info_log_fn)(mano_infer_gl_uint_t,
                                        mano_infer_gl_sizei_t,
                                        mano_infer_gl_sizei_t *,
                                        mano_infer_gl_char_t *);

typedef void (*delete_program_fn)(mano_infer_gl_uint_t);

typedef void (*get_program_binary_fn)(mano_infer_gl_uint_t,
                                      mano_infer_gl_sizei_t,
                                      mano_infer_gl_sizei_t *,
                                      mano_infer_gl_enum_t *, void *);

typedef void (*program_binary_fn)(mano_infer_gl_uint_t, mano_infer_gl_enum_t,
                                  const void *, mano_infer_gl_sizei_t);

typedef void (*use_program_fn)(mano_infer_gl_uint_t);
typedef void (*gen_buffers_fn)(mano_infer_gl_sizei_t, mano_infer_gl_uint_t *);

typedef void (*delete_buffers_fn)(mano_infer_gl_sizei_t,
                                  const mano_infer_gl_uint_t *);

typedef void (*bind_buffer_fn)(mano_infer_gl_enum_t, mano_infer_gl_uint_t);

typedef void (*buffer_storage_fn)(mano_infer_gl_enum_t,
                                  mano_infer_gl_sizeiptr_t, const void *,
                                  mano_infer_gl_bitfield_t);

typedef void (*buffer_sub_data_fn)(mano_infer_gl_enum_t, mano_infer_gl_intptr_t,
                                   mano_infer_gl_sizeiptr_t, const void *);

typedef void (*bind_buffer_base_fn)(mano_infer_gl_enum_t, mano_infer_gl_uint_t,
                                    mano_infer_gl_uint_t);

typedef void (*dispatch_compute_fn)(mano_infer_gl_uint_t, mano_infer_gl_uint_t,
                                    mano_infer_gl_uint_t);

typedef void (*memory_barrier_fn)(mano_infer_gl_bitfield_t);

typedef void *(*map_buffer_range_fn)(mano_infer_gl_enum_t,
                                     mano_infer_gl_intptr_t,
                                     mano_infer_gl_sizeiptr_t,
                                     mano_infer_gl_bitfield_t);

typedef mano_infer_gl_boolean_t (*unmap_buffer_fn)(mano_infer_gl_enum_t);

typedef void (*gen_vertex_arrays_fn)(mano_infer_gl_sizei_t,
                                     mano_infer_gl_uint_t *);

typedef void (*delete_vertex_arrays_fn)(mano_infer_gl_sizei_t,
                                        const mano_infer_gl_uint_t *);

typedef void (*bind_vertex_array_fn)(mano_infer_gl_uint_t);
typedef mano_infer_gl_enum_t (*get_error_fn)(void);
typedef void (*get_integerv_fn)(mano_infer_gl_enum_t, mano_infer_gl_int_t *);

typedef const mano_infer_gl_ubyte_t *(*get_string_fn)(mano_infer_gl_enum_t);

typedef const mano_infer_gl_ubyte_t *(*get_stringi_fn)(mano_infer_gl_enum_t,
                                                       mano_infer_gl_uint_t);

struct mano_infer_gl_api {
    create_shader_fn create_shader;
    shader_source_fn shader_source;
    compile_shader_fn compile_shader;
    get_shaderiv_fn get_shaderiv;
    get_shader_info_log_fn get_shader_info_log;
    delete_shader_fn delete_shader;
    create_program_fn create_program;
    attach_shader_fn attach_shader;
    link_program_fn link_program;
    get_programiv_fn get_programiv;
    get_program_info_log_fn get_program_info_log;
    delete_program_fn delete_program;
    get_program_binary_fn get_program_binary;
    program_binary_fn program_binary;
    use_program_fn use_program;
    gen_buffers_fn gen_buffers;
    delete_buffers_fn delete_buffers;
    bind_buffer_fn bind_buffer;
    buffer_storage_fn buffer_storage;
    buffer_sub_data_fn buffer_sub_data;
    bind_buffer_base_fn bind_buffer_base;
    dispatch_compute_fn dispatch_compute;
    memory_barrier_fn memory_barrier;
    map_buffer_range_fn map_buffer_range;
    unmap_buffer_fn unmap_buffer;
    gen_vertex_arrays_fn gen_vertex_arrays;
    delete_vertex_arrays_fn delete_vertex_arrays;
    bind_vertex_array_fn bind_vertex_array;
    get_error_fn get_error;
    get_integerv_fn get_integerv;
    get_string_fn get_string;
    get_stringi_fn get_stringi;
};

typedef struct {
    once_flag once;
    struct mano_infer_gl_api *api;
} gl_api_holder_t;

static gl_api_holder_t *gl_api_holder(void) {
    static gl_api_holder_t holder = {ONCE_FLAG_INIT, NULL};
    return &holder;
}

// EGL hands back a generic function pointer; copying its representation into
// the typed slot avoids an object/function pointer cast that C17 forbids.
static mano_status_t load_proc(const char *name, void *slot) {
    void (*generic)(void) = eglGetProcAddress(name);

    if (generic == NULL) {
        return MANO_ERR_NOT_FOUND;
    }

    memcpy(slot, &generic, sizeof(generic));
    return MANO_OK;
}

#define LOAD_PROC(name, field) load_proc(name, &api->field)

static mano_status_t resolve_procs(struct mano_infer_gl_api *api) {
    mano_status_t status = LOAD_PROC("glCreateShader", create_shader);
#define RESOLVE_PROC(name, field)                                              \
    do {                                                                       \
        if (status == MANO_OK) {                                               \
            status = LOAD_PROC(name, field);                                   \
        }                                                                      \
    } while (false)

    RESOLVE_PROC("glShaderSource", &api->shader_source);
    RESOLVE_PROC("glCompileShader", &api->compile_shader);
    RESOLVE_PROC("glGetShaderiv", &api->get_shaderiv);
    RESOLVE_PROC("glGetShaderInfoLog", &api->get_shader_info_log);
    RESOLVE_PROC("glDeleteShader", &api->delete_shader);
    RESOLVE_PROC("glCreateProgram", &api->create_program);
    RESOLVE_PROC("glAttachShader", &api->attach_shader);
    RESOLVE_PROC("glLinkProgram", &api->link_program);
    RESOLVE_PROC("glGetProgramiv", &api->get_programiv);
    RESOLVE_PROC("glGetProgramInfoLog", &api->get_program_info_log);
    RESOLVE_PROC("glDeleteProgram", &api->delete_program);
    RESOLVE_PROC("glGetProgramBinary", &api->get_program_binary);
    RESOLVE_PROC("glProgramBinary", &api->program_binary);
    RESOLVE_PROC("glUseProgram", &api->use_program);
    RESOLVE_PROC("glGenBuffers", &api->gen_buffers);
    RESOLVE_PROC("glDeleteBuffers", &api->delete_buffers);
    RESOLVE_PROC("glBindBuffer", &api->bind_buffer);
    RESOLVE_PROC("glBufferStorage", &api->buffer_storage);
    RESOLVE_PROC("glBufferSubData", &api->buffer_sub_data);
    RESOLVE_PROC("glBindBufferBase", &api->bind_buffer_base);
    RESOLVE_PROC("glDispatchCompute", &api->dispatch_compute);
    RESOLVE_PROC("glMemoryBarrier", &api->memory_barrier);
    RESOLVE_PROC("glMapBufferRange", &api->map_buffer_range);
    RESOLVE_PROC("glUnmapBuffer", &api->unmap_buffer);
    RESOLVE_PROC("glGenVertexArrays", &api->gen_vertex_arrays);
    RESOLVE_PROC("glDeleteVertexArrays", &api->delete_vertex_arrays);
    RESOLVE_PROC("glBindVertexArray", &api->bind_vertex_array);
    RESOLVE_PROC("glGetError", &api->get_error);
    RESOLVE_PROC("glGetIntegerv", &api->get_integerv);
    RESOLVE_PROC("glGetString", &api->get_string);
    RESOLVE_PROC("glGetStringi", &api->get_stringi);

    return status;
}

#undef LOAD_PROC

static void init_api(void) {
    gl_api_holder_t *holder = gl_api_holder();
    struct mano_infer_gl_api *api = calloc(1U, sizeof(*api));

    if (api != NULL && resolve_procs(api) != MANO_OK) {
        free(api);
        api = NULL;
    }

    holder->api = api;
}

static struct mano_infer_gl_api *gl_api_instance(void) {
    gl_api_holder_t *holder = gl_api_holder();
    call_once(&holder->once, init_api);
    return holder->api;
}

mano_status_t mano_infer_gl_api_load_procs(void) {
    call_once(&gl_api_holder()->once, init_api);
    return gl_api_instance() != NULL ? MANO_OK : MANO_ERR_STATE;
}

mano_infer_gl_uint_t
mano_infer_gl_api_create_shader(mano_infer_gl_enum_t type) {
    return gl_api_instance()->create_shader(type);
}

void mano_infer_gl_api_shader_source(mano_infer_gl_uint_t shader,
                                     mano_infer_gl_sizei_t count,
                                     const mano_infer_gl_char_t *const *strings,
                                     const mano_infer_gl_int_t *lengths) {
    gl_api_instance()->shader_source(shader, count, strings, lengths);
}

void mano_infer_gl_api_compile_shader(mano_infer_gl_uint_t shader) {
    gl_api_instance()->compile_shader(shader);
}

void mano_infer_gl_api_get_shaderiv(mano_infer_gl_uint_t shader,
                                    mano_infer_gl_enum_t parameter,
                                    mano_infer_gl_int_t *values) {
    gl_api_instance()->get_shaderiv(shader, parameter, values);
}

void mano_infer_gl_api_get_shader_info_log(mano_infer_gl_uint_t shader,
                                           mano_infer_gl_sizei_t capacity,
                                           mano_infer_gl_sizei_t *length,
                                           mano_infer_gl_char_t *log) {
    gl_api_instance()->get_shader_info_log(shader, capacity, length, log);
}

void mano_infer_gl_api_delete_shader(mano_infer_gl_uint_t shader) {
    gl_api_instance()->delete_shader(shader);
}

mano_infer_gl_uint_t mano_infer_gl_api_create_program(void) {
    return gl_api_instance()->create_program();
}

void mano_infer_gl_api_attach_shader(mano_infer_gl_uint_t program,
                                     mano_infer_gl_uint_t shader) {
    gl_api_instance()->attach_shader(program, shader);
}

void mano_infer_gl_api_link_program(mano_infer_gl_uint_t program) {
    gl_api_instance()->link_program(program);
}

void mano_infer_gl_api_get_programiv(mano_infer_gl_uint_t program,
                                     mano_infer_gl_enum_t parameter,
                                     mano_infer_gl_int_t *values) {
    gl_api_instance()->get_programiv(program, parameter, values);
}

void mano_infer_gl_api_get_program_info_log(mano_infer_gl_uint_t program,
                                            mano_infer_gl_sizei_t capacity,
                                            mano_infer_gl_sizei_t *length,
                                            mano_infer_gl_char_t *log) {
    gl_api_instance()->get_program_info_log(program, capacity, length, log);
}

void mano_infer_gl_api_delete_program(mano_infer_gl_uint_t program) {
    gl_api_instance()->delete_program(program);
}

void mano_infer_gl_api_get_program_binary(mano_infer_gl_uint_t program,
                                          mano_infer_gl_sizei_t capacity,
                                          mano_infer_gl_sizei_t *length,
                                          mano_infer_gl_enum_t *format,
                                          void *data) {
    gl_api_instance()->get_program_binary(program, capacity, length, format,
                                          data);
}

void mano_infer_gl_api_program_binary(mano_infer_gl_uint_t program,
                                      mano_infer_gl_enum_t format,
                                      const void *data,
                                      mano_infer_gl_sizei_t size) {
    gl_api_instance()->program_binary(program, format, data, size);
}

void mano_infer_gl_api_use_program(mano_infer_gl_uint_t program) {
    gl_api_instance()->use_program(program);
}

void mano_infer_gl_api_gen_buffers(mano_infer_gl_sizei_t count,
                                   mano_infer_gl_uint_t *buffers) {
    gl_api_instance()->gen_buffers(count, buffers);
}

void mano_infer_gl_api_delete_buffers(mano_infer_gl_sizei_t count,
                                      const mano_infer_gl_uint_t *buffers) {
    gl_api_instance()->delete_buffers(count, buffers);
}

void mano_infer_gl_api_bind_buffer(mano_infer_gl_enum_t target,
                                   mano_infer_gl_uint_t buffer) {
    gl_api_instance()->bind_buffer(target, buffer);
}

void mano_infer_gl_api_buffer_storage(mano_infer_gl_enum_t target,
                                      mano_infer_gl_sizeiptr_t size,
                                      const void *data,
                                      mano_infer_gl_bitfield_t flags) {
    gl_api_instance()->buffer_storage(target, size, data, flags);
}

void mano_infer_gl_api_buffer_sub_data(mano_infer_gl_enum_t target,
                                       mano_infer_gl_intptr_t offset,
                                       mano_infer_gl_sizeiptr_t size,
                                       const void *data) {
    gl_api_instance()->buffer_sub_data(target, offset, size, data);
}

void mano_infer_gl_api_bind_buffer_base(mano_infer_gl_enum_t target,
                                        mano_infer_gl_uint_t index,
                                        mano_infer_gl_uint_t buffer) {
    gl_api_instance()->bind_buffer_base(target, index, buffer);
}

void mano_infer_gl_api_dispatch_compute(mano_infer_gl_uint_t gx,
                                        mano_infer_gl_uint_t gy,
                                        mano_infer_gl_uint_t gz) {
    gl_api_instance()->dispatch_compute(gx, gy, gz);
}

void mano_infer_gl_api_memory_barrier(mano_infer_gl_bitfield_t barriers) {
    gl_api_instance()->memory_barrier(barriers);
}

void *mano_infer_gl_api_map_buffer_range(mano_infer_gl_enum_t target,
                                         mano_infer_gl_intptr_t offset,
                                         mano_infer_gl_sizeiptr_t length,
                                         mano_infer_gl_bitfield_t access) {
    return gl_api_instance()->map_buffer_range(target, offset, length, access);
}

mano_infer_gl_boolean_t
mano_infer_gl_api_unmap_buffer(mano_infer_gl_enum_t target) {
    return gl_api_instance()->unmap_buffer(target);
}

void mano_infer_gl_api_gen_vertex_arrays(mano_infer_gl_sizei_t count,
                                         mano_infer_gl_uint_t *arrays) {
    gl_api_instance()->gen_vertex_arrays(count, arrays);
}

void mano_infer_gl_api_delete_vertex_arrays(
    mano_infer_gl_sizei_t count, const mano_infer_gl_uint_t *arrays) {
    gl_api_instance()->delete_vertex_arrays(count, arrays);
}

void mano_infer_gl_api_bind_vertex_array(mano_infer_gl_uint_t array) {
    gl_api_instance()->bind_vertex_array(array);
}

mano_infer_gl_enum_t mano_infer_gl_api_get_error(void) {
    return gl_api_instance()->get_error();
}

void mano_infer_gl_api_get_integerv(mano_infer_gl_enum_t parameter,
                                    mano_infer_gl_int_t *values) {
    gl_api_instance()->get_integerv(parameter, values);
}

const mano_infer_gl_ubyte_t *
mano_infer_gl_api_get_string(mano_infer_gl_enum_t name) {
    return gl_api_instance()->get_string(name);
}

const mano_infer_gl_ubyte_t *
mano_infer_gl_api_get_stringi(mano_infer_gl_enum_t name,
                              mano_infer_gl_uint_t index) {
    return gl_api_instance()->get_stringi(name, index);
}
