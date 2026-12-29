/* Minimal self-contained OpenGL 3.3 Core function loader via SDL_GL_GetProcAddress.
 * Avoids GLEW/GLAD external dependencies and works cleanly on Linux and Windows. */
#ifndef OMK4_GL_H
#define OMK4_GL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#define OMK4_GL_APIENTRY __stdcall
#else
#define OMK4_GL_APIENTRY
#endif

typedef unsigned int   OMK4_GLenum;
typedef unsigned char  OMK4_GLboolean;
typedef unsigned int   OMK4_GLbitfield;
typedef signed char    OMK4_GLbyte;
typedef short          OMK4_GLshort;
typedef int            OMK4_GLint;
typedef int            OMK4_GLsizei;
typedef unsigned char  OMK4_GLubyte;
typedef unsigned short OMK4_GLushort;
typedef unsigned int   OMK4_GLuint;
typedef float          OMK4_GLfloat;
typedef double         OMK4_GLdouble;
typedef char           OMK4_GLchar;
typedef ptrdiff_t      OMK4_GLintptr;
typedef ptrdiff_t      OMK4_GLsizeiptr;
typedef uint64_t       OMK4_GLuint64;
typedef struct Omk4GLSyncObj *OMK4_GLsync;

/* Core GL 3.3 constants used by omk4_render */
#define OMK4_GL_FALSE                      0
#define OMK4_GL_TRUE                       1
#define OMK4_GL_NO_ERROR                   0

#define OMK4_GL_DEPTH_BUFFER_BIT           0x00000100u
#define OMK4_GL_STENCIL_BUFFER_BIT         0x00000400u
#define OMK4_GL_COLOR_BUFFER_BIT           0x00004000u

#define OMK4_GL_TRIANGLES                  0x0004u
#define OMK4_GL_TRIANGLE_STRIP             0x0005u

#define OMK4_GL_LESS                       0x0201u
#define OMK4_GL_LEQUAL                     0x0203u
#define OMK4_GL_ALWAYS                     0x0207u

#define OMK4_GL_ZERO                       0u
#define OMK4_GL_ONE                        1u
#define OMK4_GL_SRC_ALPHA                  0x0302u
#define OMK4_GL_ONE_MINUS_SRC_ALPHA        0x0303u

#define OMK4_GL_FRONT                      0x0404u
#define OMK4_GL_BACK                       0x0405u
#define OMK4_GL_FRONT_AND_BACK             0x0408u
#define OMK4_GL_CW                         0x0900u
#define OMK4_GL_CCW                        0x0901u

#define OMK4_GL_CULL_FACE                  0x0B44u
#define OMK4_GL_DEPTH_TEST                 0x0B71u
#define OMK4_GL_STENCIL_TEST               0x0B90u
#define OMK4_GL_BLEND                      0x0BE2u
#define OMK4_GL_SCISSOR_TEST               0x0C11u
#define OMK4_GL_POLYGON_OFFSET_FILL        0x8037u
#define OMK4_GL_MULTISAMPLE                0x809Du
#define OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE   0x809Eu

#define OMK4_GL_UNPACK_ALIGNMENT           0x0CF5u
#define OMK4_GL_PACK_ALIGNMENT             0x0D05u

#define OMK4_GL_TEXTURE_2D                 0x0DE1u
#define OMK4_GL_UNSIGNED_BYTE              0x1401u
#define OMK4_GL_UNSIGNED_SHORT             0x1403u
#define OMK4_GL_UNSIGNED_INT               0x1405u
#define OMK4_GL_FLOAT                      0x1406u
#define OMK4_GL_HALF_FLOAT                 0x140Bu

#define OMK4_GL_RGB                        0x1907u
#define OMK4_GL_RGBA                       0x1908u
#define OMK4_GL_RGBA8                      0x8058u
#define OMK4_GL_RGBA16F                    0x881Au
#define OMK4_GL_DEPTH24_STENCIL8           0x88F0u
#define OMK4_GL_DEPTH_STENCIL_ATTACHMENT   0x821Au

#define OMK4_GL_NEAREST                    0x2600u
#define OMK4_GL_LINEAR                     0x2601u
#define OMK4_GL_NEAREST_MIPMAP_NEAREST     0x2700u
#define OMK4_GL_LINEAR_MIPMAP_LINEAR       0x2703u
#define OMK4_GL_TEXTURE_MAG_FILTER         0x2800u
#define OMK4_GL_TEXTURE_MIN_FILTER         0x2801u
#define OMK4_GL_TEXTURE_WRAP_S             0x2802u
#define OMK4_GL_TEXTURE_WRAP_T             0x2803u
#define OMK4_GL_TEXTURE_MAX_LEVEL          0x813Du
#define OMK4_GL_REPEAT                     0x2901u
#define OMK4_GL_CLAMP_TO_EDGE              0x812Fu
#define OMK4_GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FEu
#define OMK4_GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FFu

#define OMK4_GL_VENDOR                     0x1F00u
#define OMK4_GL_RENDERER                   0x1F01u
#define OMK4_GL_VERSION                    0x1F02u
#define OMK4_GL_EXTENSIONS                 0x1F03u
#define OMK4_GL_NUM_EXTENSIONS             0x821Du

#define OMK4_GL_TEXTURE0                   0x84C0u
#define OMK4_GL_TEXTURE1                   0x84C1u
#define OMK4_GL_ARRAY_BUFFER               0x8892u
#define OMK4_GL_ELEMENT_ARRAY_BUFFER       0x8893u
#define OMK4_GL_STATIC_DRAW                0x88E4u
#define OMK4_GL_DYNAMIC_DRAW               0x88E8u
#define OMK4_GL_STREAM_DRAW                0x88E0u

#define OMK4_GL_FRAGMENT_SHADER            0x8B30u
#define OMK4_GL_VERTEX_SHADER              0x8B31u
#define OMK4_GL_COMPILE_STATUS             0x8B81u
#define OMK4_GL_LINK_STATUS                0x8B82u

#define OMK4_GL_FRAMEBUFFER                0x8D40u
#define OMK4_GL_READ_FRAMEBUFFER           0x8CA8u
#define OMK4_GL_DRAW_FRAMEBUFFER           0x8CA9u
#define OMK4_GL_RENDERBUFFER               0x8D41u
#define OMK4_GL_COLOR_ATTACHMENT0          0x8CE0u
#define OMK4_GL_FRAMEBUFFER_COMPLETE       0x8CD5u
#define OMK4_GL_MAX_SAMPLES                0x8D57u
#define OMK4_GL_MAX_TEXTURE_SIZE           0x0D33u

/* NVIDIA GL_NVX_gpu_memory_info VRAM telemetry queries */
#define OMK4_GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX   0x9048u
#define OMK4_GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049u

/* GL 3.2+ Fence Sync (low-latency frame pacing) */
#define OMK4_GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117u
#define OMK4_GL_SYNC_FLUSH_COMMANDS_BIT    0x00000001u

#define OMK4_GL_KEEP                       0x1E00u
#define OMK4_GL_REPLACE                    0x1E01u
#define OMK4_GL_EQUAL                      0x0202u
#define OMK4_GL_NOTEQUAL                   0x0205u

typedef struct Omk4GL {
    /* Core 1.x / 2.x state & textures */
    OMK4_GLenum (OMK4_GL_APIENTRY *GetError)(void);
    const OMK4_GLubyte *(OMK4_GL_APIENTRY *GetString)(OMK4_GLenum name);
    const OMK4_GLubyte *(OMK4_GL_APIENTRY *GetStringi)(OMK4_GLenum name, OMK4_GLuint index);
    void (OMK4_GL_APIENTRY *GetIntegerv)(OMK4_GLenum pname, OMK4_GLint *data);
    void (OMK4_GL_APIENTRY *GetFloatv)(OMK4_GLenum pname, OMK4_GLfloat *data);
    void (OMK4_GL_APIENTRY *Flush)(void);
    void (OMK4_GL_APIENTRY *Viewport)(OMK4_GLint x, OMK4_GLint y, OMK4_GLsizei w, OMK4_GLsizei h);
    void (OMK4_GL_APIENTRY *Scissor)(OMK4_GLint x, OMK4_GLint y, OMK4_GLsizei w, OMK4_GLsizei h);
    void (OMK4_GL_APIENTRY *ClearColor)(OMK4_GLfloat r, OMK4_GLfloat g, OMK4_GLfloat b, OMK4_GLfloat a);
    void (OMK4_GL_APIENTRY *Clear)(OMK4_GLbitfield mask);
    void (OMK4_GL_APIENTRY *Enable)(OMK4_GLenum cap);
    void (OMK4_GL_APIENTRY *Disable)(OMK4_GLenum cap);
    void (OMK4_GL_APIENTRY *BlendFunc)(OMK4_GLenum sfactor, OMK4_GLenum dfactor);
    void (OMK4_GL_APIENTRY *DepthFunc)(OMK4_GLenum func);
    void (OMK4_GL_APIENTRY *DepthMask)(OMK4_GLboolean flag);
    void (OMK4_GL_APIENTRY *CullFace)(OMK4_GLenum mode);
    void (OMK4_GL_APIENTRY *FrontFace)(OMK4_GLenum mode);
    void (OMK4_GL_APIENTRY *PolygonOffset)(OMK4_GLfloat factor, OMK4_GLfloat units);
    void (OMK4_GL_APIENTRY *PixelStorei)(OMK4_GLenum pname, OMK4_GLint param);
    void (OMK4_GL_APIENTRY *ReadPixels)(OMK4_GLint x, OMK4_GLint y, OMK4_GLsizei w, OMK4_GLsizei h, OMK4_GLenum format, OMK4_GLenum type, void *data);
    void (OMK4_GL_APIENTRY *StencilFunc)(OMK4_GLenum func, OMK4_GLint ref, OMK4_GLuint mask);
    void (OMK4_GL_APIENTRY *StencilOp)(OMK4_GLenum sfail, OMK4_GLenum dpfail, OMK4_GLenum dppass);
    void (OMK4_GL_APIENTRY *StencilMask)(OMK4_GLuint mask);

    void (OMK4_GL_APIENTRY *GenTextures)(OMK4_GLsizei n, OMK4_GLuint *textures);
    void (OMK4_GL_APIENTRY *DeleteTextures)(OMK4_GLsizei n, const OMK4_GLuint *textures);
    void (OMK4_GL_APIENTRY *BindTexture)(OMK4_GLenum target, OMK4_GLuint texture);
    void (OMK4_GL_APIENTRY *ActiveTexture)(OMK4_GLenum texture);
    void (OMK4_GL_APIENTRY *TexParameteri)(OMK4_GLenum target, OMK4_GLenum pname, OMK4_GLint param);
    void (OMK4_GL_APIENTRY *TexParameterf)(OMK4_GLenum target, OMK4_GLenum pname, OMK4_GLfloat param);
    void (OMK4_GL_APIENTRY *GenerateMipmap)(OMK4_GLenum target);
    void (OMK4_GL_APIENTRY *TexImage2D)(OMK4_GLenum target, OMK4_GLint level, OMK4_GLint internalformat, OMK4_GLsizei w, OMK4_GLsizei h, OMK4_GLint border, OMK4_GLenum format, OMK4_GLenum type, const void *data);
    void (OMK4_GL_APIENTRY *TexSubImage2D)(OMK4_GLenum target, OMK4_GLint level, OMK4_GLint xoff, OMK4_GLint yoff, OMK4_GLsizei w, OMK4_GLsizei h, OMK4_GLenum format, OMK4_GLenum type, const void *data);

    void (OMK4_GL_APIENTRY *DrawArrays)(OMK4_GLenum mode, OMK4_GLint first, OMK4_GLsizei count);
    void (OMK4_GL_APIENTRY *DrawElements)(OMK4_GLenum mode, OMK4_GLsizei count, OMK4_GLenum type, const void *indices);

    /* Buffers & VAOs */
    void (OMK4_GL_APIENTRY *GenVertexArrays)(OMK4_GLsizei n, OMK4_GLuint *arrays);
    void (OMK4_GL_APIENTRY *DeleteVertexArrays)(OMK4_GLsizei n, const OMK4_GLuint *arrays);
    void (OMK4_GL_APIENTRY *BindVertexArray)(OMK4_GLuint array);
    void (OMK4_GL_APIENTRY *GenBuffers)(OMK4_GLsizei n, OMK4_GLuint *buffers);
    void (OMK4_GL_APIENTRY *DeleteBuffers)(OMK4_GLsizei n, const OMK4_GLuint *buffers);
    void (OMK4_GL_APIENTRY *BindBuffer)(OMK4_GLenum target, OMK4_GLuint buffer);
    void (OMK4_GL_APIENTRY *BufferData)(OMK4_GLenum target, OMK4_GLsizeiptr size, const void *data, OMK4_GLenum usage);
    void (OMK4_GL_APIENTRY *BufferSubData)(OMK4_GLenum target, OMK4_GLintptr offset, OMK4_GLsizeiptr size, const void *data);
    void (OMK4_GL_APIENTRY *EnableVertexAttribArray)(OMK4_GLuint index);
    void (OMK4_GL_APIENTRY *VertexAttribPointer)(OMK4_GLuint index, OMK4_GLint size, OMK4_GLenum type, OMK4_GLboolean normalized, OMK4_GLsizei stride, const void *pointer);

    /* Shaders & Programs */
    OMK4_GLuint (OMK4_GL_APIENTRY *CreateShader)(OMK4_GLenum type);
    void (OMK4_GL_APIENTRY *DeleteShader)(OMK4_GLuint shader);
    void (OMK4_GL_APIENTRY *ShaderSource)(OMK4_GLuint shader, OMK4_GLsizei count, const OMK4_GLchar *const *string, const OMK4_GLint *length);
    void (OMK4_GL_APIENTRY *CompileShader)(OMK4_GLuint shader);
    void (OMK4_GL_APIENTRY *GetShaderiv)(OMK4_GLuint shader, OMK4_GLenum pname, OMK4_GLint *params);
    void (OMK4_GL_APIENTRY *GetShaderInfoLog)(OMK4_GLuint shader, OMK4_GLsizei maxLength, OMK4_GLsizei *length, OMK4_GLchar *infoLog);
    OMK4_GLuint (OMK4_GL_APIENTRY *CreateProgram)(void);
    void (OMK4_GL_APIENTRY *DeleteProgram)(OMK4_GLuint program);
    void (OMK4_GL_APIENTRY *AttachShader)(OMK4_GLuint program, OMK4_GLuint shader);
    void (OMK4_GL_APIENTRY *LinkProgram)(OMK4_GLuint program);
    void (OMK4_GL_APIENTRY *GetProgramiv)(OMK4_GLuint program, OMK4_GLenum pname, OMK4_GLint *params);
    void (OMK4_GL_APIENTRY *GetProgramInfoLog)(OMK4_GLuint program, OMK4_GLsizei maxLength, OMK4_GLsizei *length, OMK4_GLchar *infoLog);
    void (OMK4_GL_APIENTRY *UseProgram)(OMK4_GLuint program);
    OMK4_GLint (OMK4_GL_APIENTRY *GetUniformLocation)(OMK4_GLuint program, const OMK4_GLchar *name);
    void (OMK4_GL_APIENTRY *Uniform1i)(OMK4_GLint loc, OMK4_GLint v0);
    void (OMK4_GL_APIENTRY *Uniform1f)(OMK4_GLint loc, OMK4_GLfloat v0);
    void (OMK4_GL_APIENTRY *Uniform2f)(OMK4_GLint loc, OMK4_GLfloat v0, OMK4_GLfloat v1);
    void (OMK4_GL_APIENTRY *Uniform3f)(OMK4_GLint loc, OMK4_GLfloat v0, OMK4_GLfloat v1, OMK4_GLfloat v2);
    void (OMK4_GL_APIENTRY *Uniform4f)(OMK4_GLint loc, OMK4_GLfloat v0, OMK4_GLfloat v1, OMK4_GLfloat v2, OMK4_GLfloat v3);
    void (OMK4_GL_APIENTRY *Uniform3fv)(OMK4_GLint loc, OMK4_GLsizei count, const OMK4_GLfloat *value);
    void (OMK4_GL_APIENTRY *Uniform4fv)(OMK4_GLint loc, OMK4_GLsizei count, const OMK4_GLfloat *value);
    void (OMK4_GL_APIENTRY *UniformMatrix4fv)(OMK4_GLint loc, OMK4_GLsizei count, OMK4_GLboolean transpose, const OMK4_GLfloat *value);

    /* Framebuffers & Renderbuffers */
    void (OMK4_GL_APIENTRY *GenFramebuffers)(OMK4_GLsizei n, OMK4_GLuint *framebuffers);
    void (OMK4_GL_APIENTRY *DeleteFramebuffers)(OMK4_GLsizei n, const OMK4_GLuint *framebuffers);
    void (OMK4_GL_APIENTRY *BindFramebuffer)(OMK4_GLenum target, OMK4_GLuint framebuffer);
    void (OMK4_GL_APIENTRY *FramebufferTexture2D)(OMK4_GLenum target, OMK4_GLenum attachment, OMK4_GLenum textarget, OMK4_GLuint texture, OMK4_GLint level);
    OMK4_GLenum (OMK4_GL_APIENTRY *CheckFramebufferStatus)(OMK4_GLenum target);
    void (OMK4_GL_APIENTRY *GenRenderbuffers)(OMK4_GLsizei n, OMK4_GLuint *renderbuffers);
    void (OMK4_GL_APIENTRY *DeleteRenderbuffers)(OMK4_GLsizei n, const OMK4_GLuint *renderbuffers);
    void (OMK4_GL_APIENTRY *BindRenderbuffer)(OMK4_GLenum target, OMK4_GLuint renderbuffer);
    void (OMK4_GL_APIENTRY *RenderbufferStorage)(OMK4_GLenum target, OMK4_GLenum internalformat, OMK4_GLsizei w, OMK4_GLsizei h);
    void (OMK4_GL_APIENTRY *RenderbufferStorageMultisample)(OMK4_GLenum target, OMK4_GLsizei samples, OMK4_GLenum internalformat, OMK4_GLsizei w, OMK4_GLsizei h);
    void (OMK4_GL_APIENTRY *BlitFramebuffer)(OMK4_GLint srcX0, OMK4_GLint srcY0, OMK4_GLint srcX1, OMK4_GLint srcY1, OMK4_GLint dstX0, OMK4_GLint dstY0, OMK4_GLint dstX1, OMK4_GLint dstY1, OMK4_GLbitfield mask, OMK4_GLenum filter);
    void (OMK4_GL_APIENTRY *FramebufferRenderbuffer)(OMK4_GLenum target, OMK4_GLenum attachment, OMK4_GLenum renderbuffertarget, OMK4_GLuint renderbuffer);

    /* Optional GL 3.2+ Sync Fences for low-latency frame pacing */
    OMK4_GLsync (OMK4_GL_APIENTRY *FenceSync)(OMK4_GLenum condition, OMK4_GLbitfield flags);
    OMK4_GLenum (OMK4_GL_APIENTRY *ClientWaitSync)(OMK4_GLsync sync, OMK4_GLbitfield flags, OMK4_GLuint64 timeout);
    void (OMK4_GL_APIENTRY *DeleteSync)(OMK4_GLsync sync);
} Omk4GL;

typedef void *(*Omk4GLGetProcFn)(const char *name);

/* Load all OpenGL 3.3 Core entry points into out_gl. Returns true iff every
 * required symbol resolved cleanly. */
bool omk4_gl_load(Omk4GL *out_gl, Omk4GLGetProcFn get_proc);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_GL_H */
