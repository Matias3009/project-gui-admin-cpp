// cube.cpp -- the 3D cube.
//
// What changes from 2D (see the triangle project and corner_quad.cpp):
//
//  * vertices have x, y AND z, plus a NORMAL (the direction the face looks
//    at) and a COLOR. A cube has 8 corners, but each corner belongs to 3
//    faces with 3 different colors/normals, so we store each face
//    separately: 6 faces x 2 triangles x 3 vertices = 36 vertices.
//
//  * the vertex shader multiplies by a 4x4 matrix (u_mvp) instead of a 2x2
//    rotation: model (spin) -> view (camera back 4 units) -> projection.
//
//  * DEPTH TEST: several faces cover the same pixel. The GPU keeps a depth
//    buffer (one distance per pixel) and only writes a fragment if it is
//    closer than what is already there. Without glEnable(GL_DEPTH_TEST) the
//    face drawn LAST would win, and back faces would show through.
//
//  * simple lighting in the fragment shader: a face facing the light keeps
//    its full color, a face turned away gets darker (Lambert's cosine law:
//    brightness = dot(normal, light_direction)). It is what makes the cube
//    read as 3D instead of six flat stickers.
#include "cube.hpp"

#include "gl_loader.hpp"
#include "shader.hpp"

#include <numbers>

static const char* VERTEX_SRC = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec3 a_color;

uniform mat4 u_mvp;     // projection * view * model
uniform mat4 u_model;   // only the model part, to turn the normals

out vec3 v_normal;      // interpolated (identical on a flat face)
out vec3 v_color;

void main() {
    gl_Position = u_mvp * vec4(a_pos, 1.0);
    // w = 0.0: a direction is rotated but not moved by a translation
    v_normal = (u_model * vec4(a_normal, 0.0)).xyz;
    v_color = a_color;
}
)glsl";

static const char* FRAGMENT_SRC = R"glsl(
#version 330 core
in vec3 v_normal;
in vec3 v_color;
out vec4 frag_color;

uniform vec3 u_light_dir;   // direction TOWARDS the light, normalized

void main() {
    // Interpolation can shorten the vector a little: normalize again.
    vec3 n = normalize(v_normal);
    // Lambert: 1.0 when the face looks straight at the light, 0.0 at 90 deg.
    float diffuse = max(dot(n, u_light_dir), 0.0);
    // Ambient light so that faces in shadow are not pure black.
    float light = 0.35 + 0.65 * diffuse;
    frag_color = vec4(v_color * light, 1.0);
}
)glsl";

// One face = 2 triangles. Corners a,b,c,d go counter-clockwise when the
// face is seen from outside.
struct Face {
    float a[3], b[3], c[3], d[3];
    float normal[3];
    float color[3];
};

static constexpr Face FACES[6] = {
    //   a              b              c              d             normal        color
    {{-1,-1, 1}, { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1}, { 0, 0, 1}, {0.90f, 0.20f, 0.20f}},  // front  red
    {{ 1,-1,-1}, {-1,-1,-1}, {-1, 1,-1}, { 1, 1,-1}, { 0, 0,-1}, {0.20f, 0.75f, 0.30f}},  // back   green
    {{-1,-1,-1}, {-1,-1, 1}, {-1, 1, 1}, {-1, 1,-1}, {-1, 0, 0}, {0.20f, 0.40f, 0.90f}},  // left   blue
    {{ 1,-1, 1}, { 1,-1,-1}, { 1, 1,-1}, { 1, 1, 1}, { 1, 0, 0}, {0.95f, 0.80f, 0.20f}},  // right  yellow
    {{-1, 1, 1}, { 1, 1, 1}, { 1, 1,-1}, {-1, 1,-1}, { 0, 1, 0}, {0.70f, 0.30f, 0.85f}},  // top    purple
    {{-1,-1,-1}, { 1,-1,-1}, { 1,-1, 1}, {-1,-1, 1}, { 0,-1, 0}, {0.95f, 0.55f, 0.15f}},  // bottom orange
};

Cube::Cube()
{
    program_ = make_program(VERTEX_SRC, FRAGMENT_SRC);
    if (!program_)
        return;
    u_mvp_ = gl::GetUniformLocation(program_, "u_mvp");
    u_model_ = gl::GetUniformLocation(program_, "u_model");
    u_light_ = gl::GetUniformLocation(program_, "u_light_dir");

    // Expand the 6 faces into 36 vertices of 9 floats each.
    float data[36 * 9];
    std::size_t n = 0;
    for (const Face& f : FACES) {
        const float* corners[6] = {f.a, f.b, f.c, f.a, f.c, f.d};   // 2 triangles
        for (const float* p : corners) {
            for (int i = 0; i < 3; ++i) data[n++] = p[i] * 0.5f;    // cube of side 1
            for (int i = 0; i < 3; ++i) data[n++] = f.normal[i];
            for (int i = 0; i < 3; ++i) data[n++] = f.color[i];
        }
    }
    const GLsizei stride = 9 * sizeof(float);

    gl::GenVertexArrays(1, &vao_);
    gl::BindVertexArray(vao_);
    gl::GenBuffers(1, &vbo_);
    gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
    gl::BufferData(GL_ARRAY_BUFFER, sizeof data, data, GL_STATIC_DRAW);
    for (GLuint attr = 0; attr < 3; ++attr) {      // pos, normal, color
        gl::VertexAttribPointer(attr, 3, GL_FLOAT, GL_FALSE, stride,
                                reinterpret_cast<const void*>(attr * 3 * sizeof(float)));
        gl::EnableVertexAttribArray(attr);
    }
    gl::BindVertexArray(0);
}

Cube::~Cube()
{
    if (vbo_) gl::DeleteBuffers(1, &vbo_);
    if (vao_) gl::DeleteVertexArrays(1, &vao_);
    if (program_) gl::DeleteProgram(program_);
}

Mat4 Cube::model_at(float seconds)
{
    const float angle = 2.0f * std::numbers::pi_v<float> * revolutions_per_second * seconds;
    // spin around a tilted axis so that 3 faces are visible at once
    return rotate(angle, 0.4f, 1.0f, 0.2f) * rotate(0.5f, 1.0f, 0.0f, 0.0f);
}

void Cube::draw(float seconds, float aspect) const
{
    if (!program_)
        return;
    const Mat4 model = model_at(seconds);
    const Mat4 view = translate(0.0f, 0.0f, -3.0f);           // camera 3 units back
    const Mat4 proj = perspective(std::numbers::pi_v<float> / 4.0f, aspect, 0.1f, 100.0f);
    const Mat4 mvp = proj * view * model;

    gl::UseProgram(program_);
    gl::UniformMatrix4fv(u_mvp_, 1, GL_FALSE, mvp.data());
    gl::UniformMatrix4fv(u_model_, 1, GL_FALSE, model.data());
    gl::Uniform3f(u_light_, 0.37f, 0.74f, 0.56f);             // up-right-front, length 1
    gl::BindVertexArray(vao_);
    gl::DrawArrays(GL_TRIANGLES, 0, 36);
    gl::BindVertexArray(0);
}
