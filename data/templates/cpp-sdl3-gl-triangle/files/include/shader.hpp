// shader.hpp -- compile and link GLSL shader programs.
//
// A *shader* is a small program that runs on the GPU. A *program* is a
// vertex shader + a fragment shader linked together (see corner_quad.cpp
// for the long explanation of what each one does).
//
// OpenGL compiles GLSL source at run time, inside the driver, so compile
// errors appear when the program RUNS, not when g++ builds it. That is why
// these helpers print the driver's error log and return 0 on failure.
#pragma once

#include <SDL3/SDL_opengl.h>

// (GLenum type, const char* source)
// compiles one shader (GL_VERTEX_SHADER or GL_FRAGMENT_SHADER);
// returns its id, or 0 after logging the compiler errors
GLuint compile_shader(GLenum type, const char* source);

// (const char* vertex_source, const char* fragment_source)
// compiles both shaders and links them into a program;
// returns the program id, or 0 after logging the errors
GLuint make_program(const char* vertex_source, const char* fragment_source);
