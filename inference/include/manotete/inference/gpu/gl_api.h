#ifndef MANO_INFERENCE_GPU_GL_API_H
#define MANO_INFERENCE_GPU_GL_API_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"

/// OpenGL scalar types, matching the GL 4.4 core ABI.
typedef unsigned int mano_infer_gl_enum_t;

typedef unsigned int mano_infer_gl_uint_t;
typedef int mano_infer_gl_int_t;
typedef int mano_infer_gl_sizei_t;
typedef unsigned char mano_infer_gl_boolean_t;
typedef char mano_infer_gl_char_t;
typedef ptrdiff_t mano_infer_gl_sizeiptr_t;
typedef ptrdiff_t mano_infer_gl_intptr_t;
typedef unsigned int mano_infer_gl_bitfield_t;
typedef unsigned char mano_infer_gl_ubyte_t;

/// OpenGL entry points resolved from EGL and shared by the GL backend's
/// translation units.
typedef struct mano_infer_gl_api mano_infer_gl_api_t;

/// Resolves the entry points against the currently bound EGL context.
/// @return OK when every required entry point is available, ERR_STATE
/// otherwise.
mano_status_t mano_infer_gl_api_load_procs(void);

mano_infer_gl_uint_t mano_infer_gl_api_create_shader(mano_infer_gl_enum_t type);

void mano_infer_gl_api_shader_source(mano_infer_gl_uint_t shader,
                                     mano_infer_gl_sizei_t count,
                                     const mano_infer_gl_char_t *const *strings,
                                     const mano_infer_gl_int_t *lengths);

void mano_infer_gl_api_compile_shader(mano_infer_gl_uint_t shader);

void mano_infer_gl_api_get_shaderiv(mano_infer_gl_uint_t shader,
                                    mano_infer_gl_enum_t parameter,
                                    mano_infer_gl_int_t *values);

void mano_infer_gl_api_get_shader_info_log(mano_infer_gl_uint_t shader,
                                           mano_infer_gl_sizei_t capacity,
                                           mano_infer_gl_sizei_t *length,
                                           mano_infer_gl_char_t *log);

void mano_infer_gl_api_delete_shader(mano_infer_gl_uint_t shader);

mano_infer_gl_uint_t mano_infer_gl_api_create_program(void);

void mano_infer_gl_api_attach_shader(mano_infer_gl_uint_t program,
                                     mano_infer_gl_uint_t shader);

void mano_infer_gl_api_link_program(mano_infer_gl_uint_t program);

void mano_infer_gl_api_get_programiv(mano_infer_gl_uint_t program,
                                     mano_infer_gl_enum_t parameter,
                                     mano_infer_gl_int_t *values);

void mano_infer_gl_api_get_program_info_log(mano_infer_gl_uint_t program,
                                            mano_infer_gl_sizei_t capacity,
                                            mano_infer_gl_sizei_t *length,
                                            mano_infer_gl_char_t *log);

void mano_infer_gl_api_delete_program(mano_infer_gl_uint_t program);

void mano_infer_gl_api_get_program_binary(mano_infer_gl_uint_t program,
                                          mano_infer_gl_sizei_t capacity,
                                          mano_infer_gl_sizei_t *length,
                                          mano_infer_gl_enum_t *format,
                                          void *data);

void mano_infer_gl_api_program_binary(mano_infer_gl_uint_t program,
                                      mano_infer_gl_enum_t format,
                                      const void *data,
                                      mano_infer_gl_sizei_t size);

void mano_infer_gl_api_use_program(mano_infer_gl_uint_t program);

void mano_infer_gl_api_gen_buffers(mano_infer_gl_sizei_t count,
                                   mano_infer_gl_uint_t *buffers);

void mano_infer_gl_api_delete_buffers(mano_infer_gl_sizei_t count,
                                      const mano_infer_gl_uint_t *buffers);

void mano_infer_gl_api_bind_buffer(mano_infer_gl_enum_t target,
                                   mano_infer_gl_uint_t buffer);

void mano_infer_gl_api_buffer_storage(mano_infer_gl_enum_t target,
                                      mano_infer_gl_sizeiptr_t size,
                                      const void *data,
                                      mano_infer_gl_bitfield_t flags);

void mano_infer_gl_api_buffer_sub_data(mano_infer_gl_enum_t target,
                                       mano_infer_gl_intptr_t offset,
                                       mano_infer_gl_sizeiptr_t size,
                                       const void *data);

void mano_infer_gl_api_bind_buffer_base(mano_infer_gl_enum_t target,
                                        mano_infer_gl_uint_t index,
                                        mano_infer_gl_uint_t buffer);

void mano_infer_gl_api_dispatch_compute(mano_infer_gl_uint_t gx,
                                        mano_infer_gl_uint_t gy,
                                        mano_infer_gl_uint_t gz);

void mano_infer_gl_api_memory_barrier(mano_infer_gl_bitfield_t barriers);

void *mano_infer_gl_api_map_buffer_range(mano_infer_gl_enum_t target,
                                         mano_infer_gl_intptr_t offset,
                                         mano_infer_gl_sizeiptr_t length,
                                         mano_infer_gl_bitfield_t access);

mano_infer_gl_boolean_t
mano_infer_gl_api_unmap_buffer(mano_infer_gl_enum_t target);

void mano_infer_gl_api_gen_vertex_arrays(mano_infer_gl_sizei_t count,
                                         mano_infer_gl_uint_t *arrays);

void mano_infer_gl_api_delete_vertex_arrays(mano_infer_gl_sizei_t count,
                                            const mano_infer_gl_uint_t *arrays);

void mano_infer_gl_api_bind_vertex_array(mano_infer_gl_uint_t array);

mano_infer_gl_enum_t mano_infer_gl_api_get_error(void);

void mano_infer_gl_api_get_integerv(mano_infer_gl_enum_t parameter,
                                    mano_infer_gl_int_t *values);

const mano_infer_gl_ubyte_t *
mano_infer_gl_api_get_string(mano_infer_gl_enum_t name);

const mano_infer_gl_ubyte_t *
mano_infer_gl_api_get_stringi(mano_infer_gl_enum_t name,
                              mano_infer_gl_uint_t index);

#endif // MANO_INFERENCE_GPU_GL_API_H
