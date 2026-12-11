// corner_quad.hpp -- the small rectangle in the bottom-right corner.
//
// It exists to explain shaders: its whole look comes from a short fragment
// shader. Read src/corner_quad.cpp from top to bottom; it is a tutorial.
#pragma once

#include <SDL3/SDL_opengl.h>

class CornerQuad {
public:
    // compiles the shaders and uploads the rectangle; check ok() afterwards
    CornerQuad();
    ~CornerQuad();
    CornerQuad(const CornerQuad&) = delete;
    CornerQuad& operator=(const CornerQuad&) = delete;

    // true when the shader program was built successfully
    bool ok() const { return program_ != 0; }

    // (int window_w, int window_h, float seconds)
    // draws the rectangle in the bottom-right corner of a window of that
    // size, animated with the time in seconds
    void draw(int window_w, int window_h, float seconds) const;

    // width of the rectangle in pixels
    static constexpr int width = 200;
    // height of the rectangle in pixels
    static constexpr int height = 120;
    // distance from the window border in pixels
    static constexpr int margin = 12;

private:
    // linked shader program (0 = failed)
    GLuint program_ = 0;
    // vertex array object: remembers the vertex layout
    GLuint vao_ = 0;
    // vertex buffer object: the 4 corners, in GPU memory
    GLuint vbo_ = 0;
    // location of the "u_time" uniform in the program
    GLint u_time_ = -1;
    // location of the "u_size" uniform in the program
    GLint u_size_ = -1;
};
