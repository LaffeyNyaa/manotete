#ifndef MANO_ENGINE_GPU_GL_API_H
#define MANO_ENGINE_GPU_GL_API_H

#if !defined(_WIN32)

#include <stdint.h>

#include "manotete/engine/gpu/gl_api_types.h"

/// Constants and entry points of the OpenGL backend, shared by desktop GL and
/// GLES.
#define MANO_GL_FALSE_VALUE 0U

#define MANO_GL_TRUE_VALUE 1U
#define MANO_GL_NO_ERROR 0U
#define MANO_GL_TRIANGLES 0x0004U
#define MANO_GL_BLEND 0x0BE2U
#define MANO_GL_ONE 1U
#define MANO_GL_ONE_MINUS_SRC_ALPHA 0x0303U
#define MANO_GL_COLOR_BUFFER_BIT 0x00004000U
#define MANO_GL_UNSIGNED_BYTE 0x1401U
#define MANO_GL_UNSIGNED_INT 0x1405U
#define MANO_GL_FLOAT_TYPE 0x1406U
#define MANO_GL_RED 0x1903U
#define MANO_GL_RGBA 0x1908U
#define MANO_GL_RGBA8 0x8058U
#define MANO_GL_R8 0x8229U
#define MANO_GL_TEXTURE_2D 0x0DE1U
#define MANO_GL_TEXTURE0 0x84C0U
#define MANO_GL_TEXTURE1 0x84C1U
#define MANO_GL_TEXTURE_MAG_FILTER 0x2800U
#define MANO_GL_TEXTURE_MIN_FILTER 0x2801U
#define MANO_GL_TEXTURE_WRAP_S 0x2802U
#define MANO_GL_TEXTURE_WRAP_T 0x2803U
#define MANO_GL_LINEAR 0x2601U
#define MANO_GL_CLAMP_TO_EDGE 0x812FU
#define MANO_GL_ARRAY_BUFFER 0x8892U
#define MANO_GL_ELEMENT_ARRAY_BUFFER 0x8893U
#define MANO_GL_UNIFORM_BUFFER 0x8A11U
#define MANO_GL_STREAM_DRAW 0x88E0U
#define MANO_GL_VERTEX_SHADER 0x8B31U
#define MANO_GL_FRAGMENT_SHADER 0x8B30U
#define MANO_GL_COMPILE_STATUS 0x8B81U
#define MANO_GL_LINK_STATUS 0x8B82U
#define MANO_GL_PROGRAM_BINARY_LENGTH 0x8741U
#define MANO_GL_NUM_PROGRAM_BINARY_FORMATS 0x87FEU
#define MANO_GL_UNPACK_ALIGNMENT 0x0CF5U
#define MANO_GL_UNPACK_ROW_LENGTH 0x0CF2U
#define MANO_GL_PACK_ALIGNMENT 0x0D05U
#define MANO_GL_MAX_TEXTURE_SIZE 0x0D33U
#define MANO_GL_VERSION 0x1F02U
#define MANO_GL_RENDERER_NAME 0x1F01U
#define MANO_GL_FRAMEBUFFER 0x8D40U
#define MANO_GL_COLOR_ATTACHMENT0 0x8CE0U
#define MANO_GL_FRAMEBUFFER_COMPLETE 0x8CD5U

/// Compiles and links the given sources into a program; attribute locations and
/// uniform block bindings come from the generated GLSL source.
/// @param api Entry points of the current context.
/// @param sources Vertex and fragment source pair to build.
/// @return Program handle, or 0 on compile or link failure.
uint32_t mano_gl_program_create(const mano_gl_api_t *api,
                                mano_gl_shader_sources_t sources);

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_API_H
