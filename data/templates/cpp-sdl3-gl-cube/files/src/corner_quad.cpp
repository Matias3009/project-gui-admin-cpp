// corner_quad.cpp -- a tiny rectangle drawn by a fragment shader.
//
// =====================================================================
//  SHADERS, EXPLAINED WITH THIS RECTANGLE
// =====================================================================
//
//  The GPU draws in a fixed series of steps called the PIPELINE. Two of
//  the steps are programs that WE write, in GLSL (a C-like language):
//
//    your vertices          (4 corners of the rectangle, in a buffer)
//         |
//         v
//  [ VERTEX SHADER ]        runs ONCE PER VERTEX (here: 4 times).
//         |                 Job: say WHERE the vertex is on screen, by
//         |                 writing gl_Position. It may also pass values
//         |                 ("out" variables) to the next stages.
//         v
//  [ rasterizer ]           fixed hardware, not programmable. It takes the
//         |                 triangles and finds every PIXEL they cover.
//         |                 For each pixel it INTERPOLATES the vertex
//         |                 shader outputs: halfway between a corner with
//         |                 uv=(0,0) and one with uv=(1,0), uv is (0.5,0).
//         v
//  [ FRAGMENT SHADER ]      runs ONCE PER PIXEL (here: 200 x 120 = 24000
//         |                 times per frame, all in parallel). Job: say
//         |                 WHAT COLOR that pixel is, by writing an "out
//         |                 vec4". It only knows its own inputs: it cannot
//         |                 look at its neighbours or remember the last
//         |                 frame. Everything must be computed from the
//         |                 interpolated inputs and the uniforms.
//         v
//    the framebuffer        (the window)
//
//  Data that goes in:
//    * attributes  per-vertex data from a buffer  (here: "a_pos")
//    * uniforms    one value for the whole draw call, set from C++ with
//                  gl::Uniform*  (here: "u_time" in seconds, "u_size")
//    * varyings    vertex shader "out" -> interpolated -> fragment "in"
//                  (here: "v_uv", 0..1 across the rectangle)
//
//  GLSL types used below: float, vec2 (x,y), vec3 (r,g,b), vec4 (r,g,b,a).
//  Arithmetic works per component: vec2(1,2) * 3.0 == vec2(3,6).
//  "Swizzles" pick components: c.rgb, p.yx, v.xxy ...
//  Built-ins: sin, cos, length, mix(a,b,t)=a*(1-t)+b*t, smoothstep, fract.
//
//  Try editing FRAGMENT_SRC: change the colors, the 10.0 in the rings, or
//  return `vec4(v_uv, 0.0, 1.0)` to SEE the interpolated coordinates.
//  Rebuild with `make run`. A typo prints the driver's error log.
// =====================================================================
#include "corner_quad.hpp"

#include "gl_loader.hpp"
#include "shader.hpp"

// ---------------------------------------------------------------------
// The VERTEX shader. Input: the corner position, already in "clip space"
// coordinates where the viewport goes from -1 (left/bottom) to +1
// (right/top). It copies the position and makes uv = 0..1 from it.
// ---------------------------------------------------------------------
static const char* VERTEX_SRC = R"glsl(
#version 330 core
layout(location = 0) in vec2 a_pos;   // attribute 0: one corner (-1..1)
out vec2 v_uv;                        // varying: sent to the rasterizer

void main() {
    v_uv = a_pos * 0.5 + 0.5;               // -1..1  ->  0..1
    gl_Position = vec4(a_pos, 0.0, 1.0);    // x, y, depth, w
}
)glsl";

// ---------------------------------------------------------------------
// The FRAGMENT shader. Runs for every pixel of the rectangle.
// v_uv says where in the rectangle this pixel is (0..1 in x and y).
// ---------------------------------------------------------------------
static const char* FRAGMENT_SRC = R"glsl(
#version 330 core
in  vec2 v_uv;          // interpolated from the 4 corners
out vec4 frag_color;    // the color of THIS pixel (r, g, b, alpha)

uniform float u_time;   // seconds since start, same for every pixel
uniform vec2  u_size;   // rectangle size in pixels, to keep circles round

void main() {
    // 1. Center the coordinates: p = (0,0) in the middle of the rectangle,
    //    and scale x by the aspect ratio so distances are in equal units.
    vec2 p = v_uv - 0.5;
    p.x *= u_size.x / u_size.y;

    // 2. Distance from the center. Every pixel computes its own value.
    float d = length(p);

    // 3. Rings that move outwards: sin() of the distance gives stripes,
    //    subtracting time makes them travel. Result goes from 0 to 1.
    float rings = 0.5 + 0.5 * sin(d * 30.0 - u_time * 4.0);

    // 4. Two colors that slowly change over time, blended by `rings`.
    vec3 a = vec3(0.10, 0.15, 0.35);
    vec3 b = 0.5 + 0.5 * cos(u_time + vec3(0.0, 2.0, 4.0));  // a rainbow
    vec3 color = mix(a, b, rings);

    // 5. Darken the border: smoothstep(e0, e1, x) is 0 below e0, 1 above
    //    e1 and a smooth curve in between. 1.0 inside, 0.0 at the edges.
    vec2 edge = min(v_uv, 1.0 - v_uv);
    float border = smoothstep(0.0, 0.04, min(edge.x, edge.y));
    frag_color = vec4(color * border, 1.0);
}
)glsl";

CornerQuad::CornerQuad()
{
    program_ = make_program(VERTEX_SRC, FRAGMENT_SRC);
    if (!program_)
        return;
    u_time_ = gl::GetUniformLocation(program_, "u_time");
    u_size_ = gl::GetUniformLocation(program_, "u_size");

    // Two triangles covering the whole viewport, as a "triangle strip":
    // corners in the order bottom-left, bottom-right, top-left, top-right.
    const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};

    gl::GenVertexArrays(1, &vao_);
    gl::BindVertexArray(vao_);
    gl::GenBuffers(1, &vbo_);
    gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
    gl::BufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
    // attribute 0 = 2 floats per vertex, tightly packed
    gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    gl::EnableVertexAttribArray(0);
    gl::BindVertexArray(0);
}

CornerQuad::~CornerQuad()
{
    if (vbo_) gl::DeleteBuffers(1, &vbo_);
    if (vao_) gl::DeleteVertexArrays(1, &vao_);
    if (program_) gl::DeleteProgram(program_);
}

void CornerQuad::draw(int window_w, int window_h, float seconds) const
{
    if (!program_)
        return;
    // The viewport maps clip space (-1..1) to a pixel rectangle. We point it
    // at the corner, so our "full screen" quad only covers that corner.
    // OpenGL counts y from the BOTTOM of the window, so y = margin.
    gl::Viewport(window_w - width - margin, margin, width, height);

    gl::UseProgram(program_);
    gl::Uniform1f(u_time_, seconds);
    gl::Uniform2f(u_size_, static_cast<float>(width), static_cast<float>(height));
    gl::BindVertexArray(vao_);
    gl::DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl::BindVertexArray(0);

    gl::Viewport(0, 0, window_w, window_h);   // restore for the next draw
}
