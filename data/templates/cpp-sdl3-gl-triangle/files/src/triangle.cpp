// triangle.cpp -- the rotating triangle.
//
// Each vertex carries a position AND a color. The rasterizer interpolates
// the color between the 3 corners, which is what makes the famous smooth
// red-green-blue gradient: we never compute it ourselves.
// The rotation happens in the vertex shader, with a 2D rotation matrix.
#include "triangle.hpp"

#include "gl_loader.hpp"
#include "shader.hpp"

#include <numbers>

static const char* VERTEX_SRC = R"glsl(
#version 330 core
layout(location = 0) in vec2 a_pos;     // attribute 0: x, y
layout(location = 1) in vec3 a_color;   // attribute 1: r, g, b
out vec3 v_color;                       // to be interpolated per pixel

uniform float u_angle;    // radians
uniform float u_aspect;   // window width / height

void main() {
    float c = cos(u_angle), s = sin(u_angle);
    // GLSL matrices are given column by column: this is
    //   | c  -s |
    //   | s   c |      (counter-clockwise rotation)
    mat2 rotate = mat2(c, s, -s, c);
    vec2 p = rotate * a_pos;
    p.x /= u_aspect;                    // undo the window stretching
    gl_Position = vec4(p, 0.0, 1.0);
    v_color = a_color;
}
)glsl";

static const char* FRAGMENT_SRC = R"glsl(
#version 330 core
in  vec3 v_color;         // already blended between the 3 corners
out vec4 frag_color;
void main() {
    frag_color = vec4(v_color, 1.0);
}
)glsl";

Triangle::Triangle()
{
    program_ = make_program(VERTEX_SRC, FRAGMENT_SRC);
    if (!program_)
        return;
    u_angle_ = gl::GetUniformLocation(program_, "u_angle");
    u_aspect_ = gl::GetUniformLocation(program_, "u_aspect");

    // Interleaved: x, y, r, g, b for each vertex. The triangle is centered
    // on (0,0) so that it spins around its middle.
    const float vertices[] = {
        //   x       y      r     g     b
         0.0f,   0.6f,   1.0f, 0.0f, 0.0f,   // top    - red
        -0.52f, -0.3f,   0.0f, 1.0f, 0.0f,   // left   - green
         0.52f, -0.3f,   0.0f, 0.0f, 1.0f,   // right  - blue
    };
    const GLsizei stride = 5 * sizeof(float);

    gl::GenVertexArrays(1, &vao_);
    gl::BindVertexArray(vao_);
    gl::GenBuffers(1, &vbo_);
    gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
    gl::BufferData(GL_ARRAY_BUFFER, sizeof vertices, vertices, GL_STATIC_DRAW);
    // attribute 0: 2 floats starting at byte 0 of each vertex
    gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
    gl::EnableVertexAttribArray(0);
    // attribute 1: 3 floats starting at byte 8 (after x and y)
    gl::VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                            reinterpret_cast<const void*>(2 * sizeof(float)));
    gl::EnableVertexAttribArray(1);
    gl::BindVertexArray(0);
}

Triangle::~Triangle()
{
    if (vbo_) gl::DeleteBuffers(1, &vbo_);
    if (vao_) gl::DeleteVertexArrays(1, &vao_);
    if (program_) gl::DeleteProgram(program_);
}

float Triangle::angle_at(float seconds)
{
    return 2.0f * std::numbers::pi_v<float> * revolutions_per_second * seconds;
}

void Triangle::draw(float seconds, float aspect) const
{
    if (!program_)
        return;
    gl::UseProgram(program_);
    gl::Uniform1f(u_angle_, angle_at(seconds));
    gl::Uniform1f(u_aspect_, aspect);
    gl::BindVertexArray(vao_);
    gl::DrawArrays(GL_TRIANGLES, 0, 3);
    gl::BindVertexArray(0);
}
