// triangle.hpp -- the classic red/green/blue OpenGL triangle, rotating.
#pragma once

#include <SDL3/SDL_opengl.h>

class Triangle {
public:
    // speed of the rotation: half a turn per second
    static constexpr float revolutions_per_second = 0.5f;

    // compiles the shaders and uploads the 3 vertices; check ok() afterwards
    Triangle();
    ~Triangle();
    Triangle(const Triangle&) = delete;
    Triangle& operator=(const Triangle&) = delete;

    // true when the shader program was built successfully
    bool ok() const { return program_ != 0; }

    // (float seconds, float aspect)
    // draws the triangle rotated by seconds * 0.5 turns; ASPECT is
    // width / height of the window, so the triangle is not stretched
    void draw(float seconds, float aspect) const;

    // (float seconds)
    // the rotation angle in radians at that time (2*pi*0.5*seconds)
    static float angle_at(float seconds);

private:
    // linked shader program (0 = failed)
    GLuint program_ = 0;
    // vertex array object: remembers the vertex layout
    GLuint vao_ = 0;
    // vertex buffer: 3 vertices x (x, y, r, g, b)
    GLuint vbo_ = 0;
    // location of the "u_angle" uniform
    GLint u_angle_ = -1;
    // location of the "u_aspect" uniform
    GLint u_aspect_ = -1;
};
