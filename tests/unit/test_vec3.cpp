// SPDX-License-Identifier: MIT
#include <wbsim/vec3.h>

#include "harness.h"

using namespace wb;

WB_TEST(vec3, arithmetic) {
    const Vec3 a{1, 2, 3}, b{-4, 5, 0.5};
    const Vec3 s = a + b, d = a - b, m = a * 2.0;
    WB_CHECK_NEAR(s.x, -3.0, 0.0);
    WB_CHECK_NEAR(s.y, 7.0, 0.0);
    WB_CHECK_NEAR(s.z, 3.5, 0.0);
    WB_CHECK_NEAR(d.x, 5.0, 0.0);
    WB_CHECK_NEAR(m.z, 6.0, 0.0);
    WB_CHECK_NEAR(a.Dot(b), -4.0 + 10.0 + 1.5, 1e-15);
}

WB_TEST(vec3, cross_is_orthogonal_and_right_handed) {
    const Vec3 x{1, 0, 0}, y{0, 1, 0};
    const Vec3 z = x.Cross(y);
    WB_CHECK_NEAR(z.x, 0.0, 0.0);
    WB_CHECK_NEAR(z.y, 0.0, 0.0);
    WB_CHECK_NEAR(z.z, 1.0, 0.0);
    const Vec3 a{0.3, -1.2, 2.5}, b{4.0, 0.7, -0.2};
    const Vec3 c = a.Cross(b);
    WB_CHECK_NEAR(c.Dot(a), 0.0, 1e-12);
    WB_CHECK_NEAR(c.Dot(b), 0.0, 1e-12);
}

WB_TEST(vec3, norm_and_length) {
    const Vec3 a{3, 4, 12};
    WB_CHECK_NEAR(a.Len(), 13.0, 1e-12);
    WB_CHECK_NEAR(a.Norm().Len(), 1.0, 1e-15);
    // The zero vector has no direction; Norm() falls back to +x instead of producing NaN.
    const Vec3 z = Vec3{}.Norm();
    WB_CHECK_NEAR(z.x, 1.0, 0.0);
    WB_CHECK_NEAR(z.y, 0.0, 0.0);
}

WB_TEST(vec3, angle_helpers) {
    WB_CHECK_NEAR(Deg(kPi), 180.0, 1e-12);
    WB_CHECK_NEAR(Rad(90.0), kPi / 2, 1e-15);
    for (double d = -720.0; d <= 720.0; d += 37.5) WB_CHECK_NEAR(Deg(Rad(d)), d, 1e-9);
    WB_CHECK(std::isinf(kNoYaw) && kNoYaw > 0);
}
