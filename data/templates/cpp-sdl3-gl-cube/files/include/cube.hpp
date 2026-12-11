// cube.hpp -- a rotating cube with one color per face.
#pragma once

#include "math3d.hpp"

#include <SDL3/SDL_opengl.h>

class Cube {
public:
    // speed of the rotation: half a turn per second
    static constexpr float revolutions_per_second = 0.5f;

    // compiles the shaders and uploads the 36 vertices; check ok() afterwards
    Cube();
    ~Cube();
    Cube(const Cube&) = delete;
    Cube& operator=(const Cube&) = delete;

    // true when the shader program was built successfully
    bool ok() const { return program_ != 0; }

    // (float seconds)
    // the model matrix at that time: a tilted spin of 0.5 turns per second
    static Mat4 model_at(float seconds);

    // (float seconds, float aspect)
    // draws the cube; ASPECT = window width / height. Needs GL_DEPTH_TEST on
    void draw(float seconds, float aspect) const;

private:
    // linked shader program (0 = failed)
    GLuint program_ = 0;
    // vertex array object
    GLuint vao_ = 0;
    // vertex buffer: 36 vertices x (position xyz, normal xyz, color rgb)
    GLuint vbo_ = 0;
    // location of the "u_mvp" uniform (projection * view * model)
    GLint u_mvp_ = -1;
    // location of the "u_model" uniform (to rotate the normals)
    GLint u_model_ = -1;
    // location of the "u_light_dir" uniform
    GLint u_light_ = -1;
};
