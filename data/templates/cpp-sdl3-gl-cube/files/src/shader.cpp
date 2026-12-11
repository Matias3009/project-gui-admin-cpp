// shader.cpp -- GLSL compile/link helpers.
#include "shader.hpp"

#include "gl_loader.hpp"

#include <SDL3/SDL.h>

#include <string>

GLuint compile_shader(GLenum type, const char* source)
{
    GLuint id = gl::CreateShader(type);
    gl::ShaderSource(id, 1, &source, nullptr);
    gl::CompileShader(id);

    GLint ok = GL_FALSE;
    gl::GetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        gl::GetShaderiv(id, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(len > 1 ? len : 1), '\0');
        gl::GetShaderInfoLog(id, len, nullptr, log.data());
        SDL_Log("%s shader error:\n%s",
                type == GL_VERTEX_SHADER ? "vertex" : "fragment", log.c_str());
        gl::DeleteShader(id);
        return 0;
    }
    return id;
}

GLuint make_program(const char* vertex_source, const char* fragment_source)
{
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    if (!vs || !fs) {
        if (vs) gl::DeleteShader(vs);
        if (fs) gl::DeleteShader(fs);
        return 0;
    }

    GLuint prog = gl::CreateProgram();
    gl::AttachShader(prog, vs);
    gl::AttachShader(prog, fs);
    gl::LinkProgram(prog);
    // Once linked, the program keeps its own copy: the shaders can go.
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);

    GLint ok = GL_FALSE;
    gl::GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        gl::GetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(len > 1 ? len : 1), '\0');
        gl::GetProgramInfoLog(prog, len, nullptr, log.data());
        SDL_Log("link error:\n%s", log.c_str());
        gl::DeleteProgram(prog);
        return 0;
    }
    return prog;
}
