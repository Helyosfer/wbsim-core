# SPDX-License-Identifier: MIT
"""Penetration depth and temporary cavity in 10 % gelatin as functions of impact velocity.

    python python/examples/penetration_vs_velocity.py

Prints a table; the steel-sphere rows can be compared with Jussila 2004 (docs/MODEL.md), the 9 mm rows show how
depth and the cavity of a yawing bullet change with velocity in this model.
"""

import os
import sys

if os.environ.get("WBSIM_LIBRARY"):  # source checkout with a CMake-built library; else use the installed package
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import wbsim  # noqa: E402

print(f"wbsim {wbsim.version()}")
for projectile, velocities in (("steel-bb", (120, 150, 180, 250)), ("9mm-fmj", (250, 300, 360, 420))):
    print(f"\n{projectile}: {wbsim.projectiles()[projectile]}")
    print(f"{'velocity m/s':>13} {'depth mm':>9} {'max cavity mm':>14} {'max yaw deg':>12}")
    for v in velocities:
        r = wbsim.Scenario.block(projectile, "gelatin", velocity=v, length=1.0).summary()
        print(
            f"{v:>13} {1000 * r['penetration_depth_m']:>9.0f} {1000 * r['max_temporary_cavity_diameter_m']:>14.0f}"
            f" {r['max_yaw_deg']:>12.0f}"
        )
