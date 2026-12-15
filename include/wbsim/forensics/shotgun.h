// SPDX-License-Identifier: MIT
// wbsim/forensics/shotgun.h — Shotgun pellet pattern: diameter tables, distance estimate, deterministic placement.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "casing.h"
#include "../vec3.h"

namespace wb {

// ---------------------------------------------------------------- shotgun pellet pattern
// Rule-based model for the scenario layer (docs/REFERENCES.md; docs/MODEL.md). Not coupled to projectile physics,
// does not touch calibration constants. Diameter = mean of the distances between the two outermost pellets along two roughly perpendicular axes
// (SOURCE [KM41] Alfonsi 1984 p. 85 "PD"; [KM42] Çakır 2003 p. 211; [KM36] p. 989); stray pellets are excluded from the measurement.
// No general formula: linear interpolation between table points (linearity SOURCE [KM41] Table 5, r 0.988–0.997;
// [KM42] Table 2, R 0.98–1.00; [KM43] Nag and Sinha 1992 p. 105, < 20 m; [K10] p. 289). The table is valid only for the same weapon + choke +
// cartridge ([KM42] p. 215; [KM36] p. 992); for a weapon of unknown choke the estimate can be completely wrong ([KM41]
// p. 90). Deterministic: placement from a seed via casing::Rng (splitmix64, Box–Muller).
namespace shotgun {

enum class Choke { Cylinder, Half, Full };   // cylinder (no choke), half choke, full choke

struct Point { double m, meanCm, sdCm; };   // distance (m) → mean diameter ± SD (cm)

// SOURCE [KM41] Alfonsi 1984 Table 3 (00 column): Winchester-Western Super X 12/70, 9 × 00 buckshot (mean 8.30 mm,
// 3.37 g; p. 84), 70 cm barrel (pp. 84–85: full choke Lames 801, half choke Breda Antares, cylinder Breda), for each distance × choke
// 5 shots, paper target; mean ± SD (cm). No patterns excluded (6 × 3 × 2 × 5 = 180).
constexpr int kTableN = 6;
inline constexpr Point kBuck00Cylinder70[kTableN] = { {5, 7.20, 0.89}, {10, 18.25, 3.56}, {15, 24.90, 4.52},
                                                      {20, 35.00, 8.51}, {30, 60.55, 15.64}, {40, 81.25, 26.48} };
inline constexpr Point kBuck00Half70[kTableN] = { {5, 5.10, 1.26}, {10, 10.70, 2.58}, {15, 17.45, 3.45},
                                                  {20, 24.30, 7.48}, {30, 32.55, 8.52}, {40, 46.75, 13.06} };
inline constexpr Point kBuck00Full70[kTableN] = { {5, 5.40, 0.94}, {10, 9.50, 2.69}, {15, 13.95, 2.64},
                                                  {20, 18.70, 4.68}, {30, 37.30, 7.91}, {40, 44.40, 13.66} };

struct Constants {
    // ≤ 1 m single mass: the pellets make a single hole, no pattern; diameter ~2.5 cm (range 2.0–3.0). SOURCE [KM36] Tables 6–8 (≤ 1 m
    // 2.0–2.5 cm); [KM42] Table 1 p. 212 (8 mm pellets, 0.7–1 m 2.4–3.0 cm) and p. 214 (no spread closer than 1 m); [KM44]
    // Şahan 2026 (No. 6, 25–50 cm 1.94–2.07 cm, no satellite holes up to 1 m). SD 0.25 cm calculated: 2.5 ± bandK × SD = 2.0–3.0.
    double singleMassMaxM = 1.0, singleMassCm = 2.5, singleMassSdCm = 0.25;
    // Band (mean ± bandK × SD) and inverse function: bandK = 2 (~95% for a normal distribution) ESTIMATE choice. SD from 5 shots ([KM41]
    // p. 85); the prediction interval of a single pattern can be wider (calculation: t(4, 0.975) × √(1 + 1/5) ≈ 3.0 SD).
    double bandK = 2.0;
    // Search limit = last table point (40 m); beyond it the last segment is extrapolated (ESTIMATE; [KM43] p. 105: beyond 20 m
    // growth accelerates, so extrapolation is a lower bound).
    double searchMaxM = 40.0;
    // Pellet position within the pattern: 2D Gaussian, σ = diameter / 3. Shape SOURCE (qualitative) [KM39] pp. 205, 210; [KM43] pp. 118, 121
    // (Gauss–Maxwell away from the center; density peak slightly off center, difference negligible for 9 pellets). Ratio calculated: for 9 pellets
    // the expected range along one axis is 2.97 σ (range of a normal sample, n = 9), coefficient of variation of the two-axis mean
    // 0.19; in [KM41] Table 3, SD / mean is 0.12–0.26 (calculation).
    double sigmaPerDiameter = 1.0 / 3.0;
    // Stray pellet (outside the main pattern, excluded from measurement): default 0 (the scenario supplies it with its data). [KM41]: no exclusions in 180 patterns;
    // [KM42] p. 211 "unusual deviations were not taken into account" (no count); [KM39] p. 209 No. 6 (~300 pellets) 1–3 per shot.
    // Position: [KM45] Boyer et al. 1989 Table 2 (12 × 00, cylinder 50.8 cm, 6.1–12.2 m, 22 valid shots, distances to center
    // in 0.5 cm bins): the outermost pellet was counted as a "stray" if it was ≥ 1.35 times as far out as the next one (criterion ESTIMATE) →
    // 5 of 22 shots (~23%, strayRoundFraction), stray / next 1.39–1.64; taking diameter ≈ 2 × distance of the next one
    // gives 0.70–0.82 diameters from the center (calculation). Farthest observed 15.25 cm (10.7 m). Band 0.70–0.85 diameter; uniform direction ESTIMATE.
    int strayDefault = 0;
    double strayMinPerDiameter = 0.70, strayMaxPerDiameter = 0.85;
    double strayRoundFraction = 5.0 / 22.0;   // calculated from [KM45] (12-pellet load; no count for 9-pellet loads), informational only
};

inline const Point* Table(Choke c) {
    return c == Choke::Full ? kBuck00Full70 : c == Choke::Half ? kBuck00Half70 : kBuck00Cylinder70;
}

/** ≤ 1 m: no pattern, single hole (SOURCE, above). */
inline bool IsSingleMass(const Constants& C, double distanceM) { return distanceM <= C.singleMassMaxM; }

struct Band {
    double meanCm = 0.0, sdCm = 0.0;
    double Lo(double k) const { return meanCm - k * sdCm; }
    double Hi(double k) const { return meanCm + k * sdCm; }
};

/** Mean diameter and SD at a distance. ≤ 1 m single mass; 1–5 m linear interpolation between single mass and the 5 m table point
 *  (calculation: the source has no 00 point between 1 and 5 m; in [KM42] Table 1 buckshot stays tight up to ~2 m, so interpolation there
 *  gives a slightly large diameter); 5–40 m linear between table points (points SOURCE, interpolation calculated); beyond 40 m the last
 *  segment is extrapolated (ESTIMATE). SD is interpolated the same way (calculation). */
inline Band DiameterAt(const Constants& C, Choke c, double distanceM) {
    Band b;
    b.meanCm = C.singleMassCm;
    b.sdCm = C.singleMassSdCm;
    if (distanceM <= C.singleMassMaxM) return b;
    const Point* T = Table(c);
    Point prev{C.singleMassMaxM, C.singleMassCm, C.singleMassSdCm};
    for (int i = 0; i < kTableN; ++i) {
        const Point& p = T[i];
        if (distanceM <= p.m || i == kTableN - 1) {
            const double t = (distanceM - prev.m) / (p.m - prev.m);
            b.meanCm = prev.meanCm + (p.meanCm - prev.meanCm) * t;
            b.sdCm = prev.sdCm + (p.sdCm - prev.sdCm) * t;
            return b;
        }
        prev = p;
    }
    return b;
}

/** Inverse of the mean curve: distance (m) at which the diameter equals the mean. Means increase with distance in all three tables. At or below
 *  the single-mass diameter, returns 1 m (upper bound; interpret with IsSingleMass). */
inline double MeanDistanceM(const Constants& C, Choke c, double diameterCm) {
    if (diameterCm <= C.singleMassCm) return C.singleMassMaxM;
    const Point* T = Table(c);
    Point prev{C.singleMassMaxM, C.singleMassCm, C.singleMassSdCm};
    for (int i = 0; i < kTableN; ++i) {
        const Point& p = T[i];
        if (diameterCm <= p.meanCm || i == kTableN - 1)
            return prev.m + (p.m - prev.m) * (diameterCm - prev.meanCm) / (p.meanCm - prev.meanCm);
        prev = p;
    }
    return C.searchMaxM;
}

struct Range { double loM = 0.0, hiM = 0.0; bool found = false, openHigh = false; };

/** Inverse function: distance range from a measured diameter. The smallest (mean + k SD
 *  ≥ diameter) and largest (mean − k SD ≤ diameter) of the distances whose band mean ± k × SD contains it, 0 – searchMaxM, 1 cm step. openHigh: the range hit the search limit (no upper
 *  bound). Results are reported as a range (SOURCE [K10] p. 290; [KM41] p. 83: estimates from few holes are unreliable). */
inline Range DistanceFromDiameter(const Constants& C, Choke c, double diameterCm, double k) {
    Range r;
    const double step = 0.01;
    const int n = (int)std::lround(C.searchMaxM / step);
    bool lo = false, hi = false;
    for (int i = 0; i <= n; ++i) {
        const double d = i * step;
        const Band b = DiameterAt(C, c, d);
        if (!lo && b.Hi(k) >= diameterCm) { r.loM = d; lo = true; }
        if (b.Lo(k) <= diameterCm) { r.hiM = d; hi = true; }
    }
    r.found = lo && hi && r.hiM >= r.loM;
    r.openHigh = r.found && r.hiM >= C.searchMaxM - 0.5 * step;
    return r;
}

/** Oblique-shot ellipse: minor axis = diameter (axis perpendicular to the shot; distance is read from it), major axis = minor / sin α; α is the angle
 *  between the line of fire and the surface (90° = perpendicular). SOURCE [K10] pp. 290–292; [KM42] p. 215; [KM43] p. 115. */
inline double ObliqueMajorCm(double minorCm, double alphaDeg) {
    return minorCm / std::sin(Rad(std::min(90.0, std::max(1.0, alphaDeg))));
}
/** Angle of incidence from the axis ratio (degrees): α = arcsin(minor / major). SOURCE [K10] p. 290. Valid only under the obliquity
 *  assumption: with few pellets, random scatter also lowers the ratio (see Pattern). */
inline double AngleFromAxesDeg(double minorCm, double majorCm) {
    if (majorCm <= 0.0) return 90.0;
    return Deg(std::asin(std::min(1.0, std::max(0.0, minorCm / majorCm))));
}

struct Pellet { double xCm = 0.0, yCm = 0.0; bool stray = false; };

/** Seeded deterministic pattern, from the center in the target plane (cm): x the (minor) axis perpendicular to the shot, y the axis elongated by obliquity.
 *  Main pellets 2D Gaussian, σ = sigmaPerDiameter × diameter; the last `strays` pellets are strays (strayMin–strayMax × diameter from center, direction
 *  uniform). alphaDeg < 90: the y axis is stretched by 1 / sin α (same rule as ObliqueMajorCm). At single-mass distance the caller
 *  passes singleMassCm (pellets inside the single hole). */
inline std::vector<Pellet> Pattern(const Constants& C, double diameterCm, int pellets, int strays, double alphaDeg, uint64_t seed) {
    std::vector<Pellet> v;
    if (pellets <= 0) return v;
    v.reserve((size_t)pellets);
    casing::Rng R(seed);
    const int s = std::max(0, std::min(strays, pellets));
    const double sigma = C.sigmaPerDiameter * diameterCm;
    const double stretch = ObliqueMajorCm(1.0, alphaDeg);
    for (int i = 0; i < pellets; ++i) {
        Pellet p;
        if (i >= pellets - s) {
            p.stray = true;
            const double rr = diameterCm * R.Uniform(C.strayMinPerDiameter, C.strayMaxPerDiameter);
            const double a = R.Uniform(0.0, 2.0 * kPi);
            p.xCm = rr * std::cos(a);
            p.yCm = rr * std::sin(a);
        } else {
            p.xCm = sigma * R.N();
            p.yCm = sigma * R.N();
        }
        p.yCm *= stretch;
        v.push_back(p);
    }
    return v;
}

struct Measure { double xSpanCm = 0.0, ySpanCm = 0.0, meanCm = 0.0, maxRadiusCm = 0.0; int counted = 0; };

/** Measurement (strays excluded): distance between the two outermost pellets along x and y (cm), meanCm the mean of both ([KM41] PD);
 *  maxRadiusCm: pellet farthest from the center, strays included (for hit checking). */
inline Measure MeasurePattern(const std::vector<Pellet>& v) {
    Measure m;
    double x0 = 0.0, x1 = 0.0, y0 = 0.0, y1 = 0.0;
    for (const Pellet& p : v) {
        m.maxRadiusCm = std::max(m.maxRadiusCm, std::sqrt(p.xCm * p.xCm + p.yCm * p.yCm));
        if (p.stray) continue;
        if (m.counted == 0) { x0 = x1 = p.xCm; y0 = y1 = p.yCm; }
        x0 = std::min(x0, p.xCm); x1 = std::max(x1, p.xCm);
        y0 = std::min(y0, p.yCm); y1 = std::max(y1, p.yCm);
        ++m.counted;
    }
    m.xSpanCm = x1 - x0;
    m.ySpanCm = y1 - y0;
    m.meanCm = 0.5 * (m.xSpanCm + m.ySpanCm);
    return m;
}

} // namespace shotgun

} // namespace wb
