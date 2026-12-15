// SPDX-License-Identifier: MIT
// wbsim/vec3.h — Math constants, angle helpers and the Vec3 type.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <cmath>
#include <limits>

namespace wb {

constexpr double kPi = 3.14159265358979323846;
// Yaw length meaning "never yaws" (stays nose-forward). Same value as the C macro INFINITY, but a double.
constexpr double kNoYaw = std::numeric_limits<double>::infinity();
inline double Deg(double r) { return r * 180.0 / kPi; }
inline double Rad(double d) { return d * kPi / 180.0; }

// ---------------------------------------------------------------- vector
struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(double X, double Y, double Z) : x(X), y(Y), z(Z) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double Dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 Cross(const Vec3& o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    double Len() const { return std::sqrt(Dot(*this)); }
    Vec3 Norm() const { double l = Len(); return l > 0 ? *this * (1.0 / l) : Vec3{1, 0, 0}; }
};

} // namespace wb
