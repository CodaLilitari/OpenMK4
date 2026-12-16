/* Minimal self-contained OpenGL 3.3 Core dynamic loader via SDL_GL_GetProcAddress. */
#include "omk4_gl.h"

#include <stdio.h>
#include <string.h>

static bool load_proc(void *dst_fn_ptr,
                      Omk4GLGetProcFn get_proc,
                      const char *name) {
    void *sym = get_proc(name);
    if (!sym) {
        fprintf(stderr, "[omk4_gl] Failed to resolve OpenGL symbol: %s\n", name);
        return false;
    }
    /* Copy raw address via memcpy to avoid pedantic object->fn pointer cast warnings. */
    memcpy(dst_fn_ptr, &sym, sizeof(sym));
    return true;
}

static void load_proc_optional(void *dst_fn_ptr,
                               Omk4GLGetProcFn get_proc,
                               const char *name) {
    void *sym = get_proc(name);
    if (sym) {
        memcpy(dst_fn_ptr, &sym, sizeof(sym));
    }
}

#define OMK4_LOAD_GL(field, sym_name)                                         \
    do {                                                                      \
        if (!load_proc(&gl->field, get_proc, sym_name)) {                     \
            return false;                                                     \
        }                                                                     \
    } while (0)

#define OMK4_LOAD_GL_OPT(field, sym_name)                                     \
    load_proc_optional(&gl->field, get_proc, sym_name)

bool omk4_gl_load(Omk4GL *gl, Omk4GLGetProcFn get_proc) {
    if (!gl || !get_proc) {
        return false;
    }
    memset(gl, 0, sizeof(*gl));

    OMK4_LOAD_GL(GetError, "glGetError");
    OMK4_LOAD_GL(GetString, "glGetString");
    OMK4_LOAD_GL_OPT(GetStringi, "glGetStringi");
    OMK4_LOAD_GL(GetIntegerv, "glGetIntegerv");
    OMK4_LOAD_GL(GetFloatv, "glGetFloatv");
    OMK4_LOAD_GL(Flush, "glFlush");
    OMK4_LOAD_GL(Viewport, "glViewport");
    OMK4_LOAD_GL(Scissor, "glScissor");
    OMK4_LOAD_GL(ClearColor, "glClearColor");
    OMK4_LOAD_GL(Clear, "glClear");
    OMK4_LOAD_GL(Enable, "glEnable");
    OMK4_LOAD_GL(Disable, "glDisable");
    OMK4_LOAD_GL(BlendFunc, "glBlendFunc");
    OMK4_LOAD_GL(DepthFunc, "glDepthFunc");
    OMK4_LOAD_GL(DepthMask, "glDepthMask");
    OMK4_LOAD_GL(CullFace, "glCullFace");
    OMK4_LOAD_GL(FrontFace, "glFrontFace");
    OMK4_LOAD_GL(PolygonOffset, "glPolygonOffset");
    OMK4_LOAD_GL(PixelStorei, "glPixelStorei");
    OMK4_LOAD_GL(ReadPixels, "glReadPixels");
    OMK4_LOAD_GL(StencilFunc, "glStencilFunc");
    OMK4_LOAD_GL(StencilOp, "glStencilOp");
    OMK4_LOAD_GL(StencilMask, "glStencilMask");

    OMK4_LOAD_GL(GenTextures, "glGenTextures");
    OMK4_LOAD_GL(DeleteTextures, "glDeleteTextures");
    OMK4_LOAD_GL(BindTexture, "glBindTexture");
    OMK4_LOAD_GL(ActiveTexture, "glActiveTexture");
    OMK4_LOAD_GL(TexParameteri, "glTexParameteri");
    OMK4_LOAD_GL(TexParameterf, "glTexParameterf");
    OMK4_LOAD_GL(GenerateMipmap, "glGenerateMipmap");
    OMK4_LOAD_GL(TexImage2D, "glTexImage2D");
    OMK4_LOAD_GL(TexSubImage2D, "glTexSubImage2D");

    OMK4_LOAD_GL(DrawArrays, "glDrawArrays");
    OMK4_LOAD_GL(DrawElements, "glDrawElements");

    OMK4_LOAD_GL(GenVertexArrays, "glGenVertexArrays");
    OMK4_LOAD_GL(DeleteVertexArrays, "glDeleteVertexArrays");
    OMK4_LOAD_GL(BindVertexArray, "glBindVertexArray");
    OMK4_LOAD_GL(GenBuffers, "glGenBuffers");
    OMK4_LOAD_GL(DeleteBuffers, "glDeleteBuffers");
    OMK4_LOAD_GL(BindBuffer, "glBindBuffer");
    OMK4_LOAD_GL(BufferData, "glBufferData");
    OMK4_LOAD_GL(BufferSubData, "glBufferSubData");
    OMK4_LOAD_GL(EnableVertexAttribArray, "glEnableVertexAttribArray");
    OMK4_LOAD_GL(VertexAttribPointer, "glVertexAttribPointer");

    OMK4_LOAD_GL(CreateShader, "glCreateShader");
    OMK4_LOAD_GL(DeleteShader, "glDeleteShader");
    OMK4_LOAD_GL(ShaderSource, "glShaderSource");
    OMK4_LOAD_GL(CompileShader, "glCompileShader");
    OMK4_LOAD_GL(GetShaderiv, "glGetShaderiv");
    OMK4_LOAD_GL(GetShaderInfoLog, "glGetShaderInfoLog");
    OMK4_LOAD_GL(CreateProgram, "glCreateProgram");
    OMK4_LOAD_GL(DeleteProgram, "glDeleteProgram");
    OMK4_LOAD_GL(AttachShader, "glAttachShader");
    OMK4_LOAD_GL(LinkProgram, "glLinkProgram");
    OMK4_LOAD_GL(GetProgramiv, "glGetProgramiv");
    OMK4_LOAD_GL(GetProgramInfoLog, "glGetProgramInfoLog");
    OMK4_LOAD_GL(UseProgram, "glUseProgram");
    OMK4_LOAD_GL(GetUniformLocation, "glGetUniformLocation");
    OMK4_LOAD_GL(Uniform1i, "glUniform1i");
    OMK4_LOAD_GL(Uniform1f, "glUniform1f");
    OMK4_LOAD_GL(Uniform2f, "glUniform2f");
    OMK4_LOAD_GL(Uniform3f, "glUniform3f");
    OMK4_LOAD_GL(Uniform4f, "glUniform4f");
    OMK4_LOAD_GL(Uniform3fv, "glUniform3fv");
    OMK4_LOAD_GL(Uniform4fv, "glUniform4fv");
    OMK4_LOAD_GL(UniformMatrix4fv, "glUniformMatrix4fv");

    OMK4_LOAD_GL(GenFramebuffers, "glGenFramebuffers");
    OMK4_LOAD_GL(DeleteFramebuffers, "glDeleteFramebuffers");
    OMK4_LOAD_GL(BindFramebuffer, "glBindFramebuffer");
    OMK4_LOAD_GL(FramebufferTexture2D, "glFramebufferTexture2D");
    OMK4_LOAD_GL(CheckFramebufferStatus, "glCheckFramebufferStatus");
    OMK4_LOAD_GL(GenRenderbuffers, "glGenRenderbuffers");
    OMK4_LOAD_GL(DeleteRenderbuffers, "glDeleteRenderbuffers");
    OMK4_LOAD_GL(BindRenderbuffer, "glBindRenderbuffer");
    OMK4_LOAD_GL(RenderbufferStorage, "glRenderbufferStorage");
    OMK4_LOAD_GL(RenderbufferStorageMultisample, "glRenderbufferStorageMultisample");
    OMK4_LOAD_GL(BlitFramebuffer, "glBlitFramebuffer");
    OMK4_LOAD_GL(FramebufferRenderbuffer, "glFramebufferRenderbuffer");

    OMK4_LOAD_GL_OPT(FenceSync, "glFenceSync");
    OMK4_LOAD_GL_OPT(ClientWaitSync, "glClientWaitSync");
    OMK4_LOAD_GL_OPT(DeleteSync, "glDeleteSync");

    return true;
}
