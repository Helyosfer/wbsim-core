// SPDX-License-Identifier: MIT
// BallisticCore.h — engine-independent wound ballistics penetration core (C++17, header-only, no dependencies beyond the standard library).
// Units: SI (m, kg, s, J, Pa). Model decisions and sources: docs/MODEL.md, docs/REFERENCES.md.
// Confidence labels: CALIBRATED / VALIDATION / SOURCE / ESTIMATE (see docs/MODEL.md).
//
// Umbrella header: includes every module. Include a single module (e.g. <wbsim/penetration.h>) to pull in less.
#pragma once

#include "version.h"
#include "vec3.h"
#include "tissue.h"
#include "projectile.h"
#include "constants.h"
#include "penetration.h"
#include "damage.h"
#include "head.h"
#include "bleeding.h"
#include "intracranial.h"
#include "presets.h"
#include "input_check.h"
#include "montecarlo.h"
#include "forensics/fall.h"
#include "forensics/casing.h"
#include "forensics/range_of_fire.h"
#include "forensics/shotgun.h"
