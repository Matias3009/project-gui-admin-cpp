// gl_loader.cpp -- fills the gl:: function pointers.
#include "gl_loader.hpp"

#include <SDL3/SDL.h>

bool gl::load()
{
    bool ok = true;
#define GLX_LOAD_ONE(type, name)                                                  \
    name = reinterpret_cast<type>(SDL_GL_GetProcAddress("gl" #name));        \
    if (!name) {                                                             \
        SDL_Log("OpenGL function gl%s not found", #name);                    \
        ok = false;                                                          \
    }
    GL_FUNCTIONS(GLX_LOAD_ONE)
#undef GLX_LOAD_ONE
    return ok;
}
