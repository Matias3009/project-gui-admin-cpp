// math3d.hpp -- the minimum 4x4 matrix math needed for a 3D scene.
//
// (In a bigger project you would use GLM; this is ~80 lines so you can see
// that there is no magic.)
//
// A 3D point goes through three matrices before reaching the screen:
//
//   model       object space -> world space   (rotate/move THIS object)
//   view        world space  -> camera space  (where the camera is)
//   projection  camera space -> clip space    (perspective: far = smaller)
//
//   gl_Position = projection * view * model * vec4(position, 1.0)
//
// The GPU then divides x, y, z by w ("perspective divide"): that division
// is what makes distant things smaller.
//
// Storage is COLUMN-MAJOR (m[column*4 + row]) because that is what OpenGL
// expects by default in glUniformMatrix4fv(..., GL_FALSE, ...).
#pragma once

#include <array>
#include <cmath>

// A 4x4 float matrix, column-major.
struct Mat4 {
    // the 16 values; m[c * 4 + r] is row r of column c
    std::array<float, 16> m{};

    // (int row, int col)
    // element access, row first as in maths books
    float& at(int row, int col) { return m[static_cast<std::size_t>(col * 4 + row)]; }
    // (int row, int col)
    // read-only element access
    float at(int row, int col) const { return m[static_cast<std::size_t>(col * 4 + row)]; }
    // pointer for gl::UniformMatrix4fv
    const float* data() const { return m.data(); }
};

// the identity matrix: transforms every point to itself
inline Mat4 identity()
{
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        r.at(i, i) = 1.0f;
    return r;
}

// (const Mat4& a, const Mat4& b)
// matrix product a*b: applying the result = applying b first, then a
inline Mat4 operator*(const Mat4& a, const Mat4& b)
{
    Mat4 r;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k)
                s += a.at(row, k) * b.at(k, col);
            r.at(row, col) = s;
        }
    return r;
}

// (float x, float y, float z)
// moves points by (x, y, z)
inline Mat4 translate(float x, float y, float z)
{
    Mat4 r = identity();
    r.at(0, 3) = x;
    r.at(1, 3) = y;
    r.at(2, 3) = z;
    return r;
}

// (float radians, float x, float y, float z)
// rotation around the axis (x, y, z) (Rodrigues' formula); the axis is
// normalized here, so any non-zero length works
inline Mat4 rotate(float radians, float x, float y, float z)
{
    const float len = std::sqrt(x * x + y * y + z * z);
    x /= len; y /= len; z /= len;
    const float c = std::cos(radians), s = std::sin(radians), t = 1.0f - c;
    Mat4 r = identity();
    r.at(0, 0) = t * x * x + c;     r.at(0, 1) = t * x * y - s * z; r.at(0, 2) = t * x * z + s * y;
    r.at(1, 0) = t * x * y + s * z; r.at(1, 1) = t * y * y + c;     r.at(1, 2) = t * y * z - s * x;
    r.at(2, 0) = t * x * z - s * y; r.at(2, 1) = t * y * z + s * x; r.at(2, 2) = t * z * z + c;
    return r;
}

// (float fov_y_radians, float aspect, float near_z, float far_z)
// perspective projection like gluPerspective: things between near_z and
// far_z in front of the camera (looking down -z) become visible
inline Mat4 perspective(float fov_y_radians, float aspect, float near_z, float far_z)
{
    const float f = 1.0f / std::tan(fov_y_radians / 2.0f);
    Mat4 r;
    r.at(0, 0) = f / aspect;
    r.at(1, 1) = f;
    r.at(2, 2) = (far_z + near_z) / (near_z - far_z);
    r.at(2, 3) = 2.0f * far_z * near_z / (near_z - far_z);
    r.at(3, 2) = -1.0f;   // w = -z: this is what produces the perspective divide
    return r;
}
