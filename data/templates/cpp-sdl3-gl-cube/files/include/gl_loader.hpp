// gl_loader.hpp -- a tiny OpenGL 3.3 function loader (no GLEW / glad needed).
//
// Why a loader?  On Linux, libGL only promises the old OpenGL 1.x functions
// at link time. Everything newer (shaders, buffers, VAOs...) lives in the
// driver and must be looked up by name at run time, AFTER a context exists:
//
//     void* p = SDL_GL_GetProcAddress("glCreateShader");
//
// We keep the pointers in namespace `gl`, so you write gl::CreateShader(...)
// instead of glCreateShader(...). The list of functions is written once in
// GL_FUNCTIONS (an "X-macro") and expanded twice: here to declare the
// pointers, and in gl_loader.cpp to load them.
#pragma once

#include <SDL3/SDL_opengl.h>   // GL types, constants and PFN... typedefs

// The OpenGL 1.1 functions have no PFN typedef in the headers, so we make
// one with decltype on their prototypes (only the type is used, never the
// symbol, so nothing has to be linked).
using PFNGLCLEARPROC_      = decltype(&::glClear);
using PFNGLCLEARCOLORPROC_ = decltype(&::glClearColor);
using PFNGLVIEWPORTPROC_   = decltype(&::glViewport);
using PFNGLENABLEPROC_     = decltype(&::glEnable);
using PFNGLDISABLEPROC_    = decltype(&::glDisable);
using PFNGLDRAWARRAYSPROC_ = decltype(&::glDrawArrays);
using PFNGLDRAWELEMENTSPROC_ = decltype(&::glDrawElements);
using PFNGLREADPIXELSPROC_ = decltype(&::glReadPixels);
using PFNGLGETSTRINGPROC_  = decltype(&::glGetString);
using PFNGLSCISSORPROC_    = decltype(&::glScissor);

// X(type, name-without-gl-prefix)
#define GL_FUNCTIONS(X)                                       \
    X(PFNGLCLEARPROC_, Clear)                                 \
    X(PFNGLCLEARCOLORPROC_, ClearColor)                       \
    X(PFNGLVIEWPORTPROC_, Viewport)                           \
    X(PFNGLENABLEPROC_, Enable)                               \
    X(PFNGLDISABLEPROC_, Disable)                             \
    X(PFNGLDRAWARRAYSPROC_, DrawArrays)                       \
    X(PFNGLDRAWELEMENTSPROC_, DrawElements)                   \
    X(PFNGLREADPIXELSPROC_, ReadPixels)                       \
    X(PFNGLGETSTRINGPROC_, GetString)                         \
    X(PFNGLSCISSORPROC_, Scissor)                             \
    X(PFNGLCREATESHADERPROC, CreateShader)                    \
    X(PFNGLSHADERSOURCEPROC, ShaderSource)                    \
    X(PFNGLCOMPILESHADERPROC, CompileShader)                  \
    X(PFNGLGETSHADERIVPROC, GetShaderiv)                      \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)            \
    X(PFNGLDELETESHADERPROC, DeleteShader)                    \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram)                  \
    X(PFNGLATTACHSHADERPROC, AttachShader)                    \
    X(PFNGLLINKPROGRAMPROC, LinkProgram)                      \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv)                    \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)          \
    X(PFNGLUSEPROGRAMPROC, UseProgram)                        \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram)                  \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation)        \
    X(PFNGLUNIFORM1FPROC, Uniform1f)                          \
    X(PFNGLUNIFORM2FPROC, Uniform2f)                          \
    X(PFNGLUNIFORMMATRIX4FVPROC, UniformMatrix4fv)            \
    X(PFNGLUNIFORM3FPROC, Uniform3f)                          \
    X(PFNGLGENBUFFERSPROC, GenBuffers)                        \
    X(PFNGLBINDBUFFERPROC, BindBuffer)                        \
    X(PFNGLBUFFERDATAPROC, BufferData)                        \
    X(PFNGLDELETEBUFFERSPROC, DeleteBuffers)                  \
    X(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays)              \
    X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray)              \
    X(PFNGLDELETEVERTEXARRAYSPROC, DeleteVertexArrays)        \
    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer)      \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray)

namespace gl {
#define GL_DECLARE(type, name) inline type name = nullptr;
GL_FUNCTIONS(GL_DECLARE)
#undef GL_DECLARE

// (void)
// loads every function of GL_FUNCTIONS with SDL_GL_GetProcAddress;
// needs a current OpenGL context; returns false (and logs the name) if one
// is missing
bool load();
}  // namespace gl
