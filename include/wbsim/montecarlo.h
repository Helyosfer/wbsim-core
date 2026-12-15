// SPDX-License-Identifier: MIT
// wbsim/montecarlo.h — Shot-to-shot scatter (Monte Carlo) and one-at-a-time sensitivity of model constants.
// Part of wbsim-core. Units: SI. Background: docs/UNCERTAINTY.md.
//
// A single run of the integrator is deterministic. Real shots scatter because the entry yaw, the orientation of
// the yaw plane, the fragmentation draw and the bone details differ from shot to shot. RunMonteCarlo draws these
// (docs/MODEL.md §5) and summarizes the outcome as percentiles. Sensitivity() answers a different question: how
// much does an output depend on each model constant (elasticity d ln y / d ln k)?
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "penetration.h"

namespace wb {
namespace mc {

/** What is drawn per shot. Defaults follow docs/MODEL.md: ψ0 uniform in 1–3° (Fackler 1987, SOURCE range),
 *  yaw-plane azimuth uniform, fragmentation and bone randomness on. */
struct Spread {
    double psi0MinDeg = 1.0, psi0MaxDeg = 3.0;
    bool randomAzimuth = true;
    bool randomFragRoll = true;
    bool boneRandomness = true;  // bone yaw kick and bevel ratio (Options::rng)
};

/** Outcome of one shot. */
struct Shot {
    double psi0 = 0, azimuth = 0;  // drawn inputs (rad)
    double depth = 0, vEnd = 0, energyDeposited = 0, maxCavD = 0, sMaxCav = 0, maxYaw = 0, theta = 0;
    bool exited = false, fragmented = false;
};

/** Distribution summary; percentiles by linear interpolation between order statistics (Hyndman–Fan type 7). */
struct Stats {
    double mean = 0, sd = 0, min = 0, p05 = 0, p25 = 0, p50 = 0, p75 = 0, p95 = 0, max = 0;
};

inline double Percentile(const std::vector<double>& sorted, double q) {
    if (sorted.empty()) return std::nan("");
    const double h = (static_cast<double>(sorted.size()) - 1.0) * q;
    const size_t lo = static_cast<size_t>(std::floor(h));
    const size_t hi = std::min(lo + 1, sorted.size() - 1);
    return sorted[lo] + (h - static_cast<double>(lo)) * (sorted[hi] - sorted[lo]);
}

inline Stats Describe(std::vector<double> x) {
    Stats s;
    if (x.empty()) return s;
    std::sort(x.begin(), x.end());
    double sum = 0;
    for (double v : x) sum += v;
    s.mean = sum / static_cast<double>(x.size());
    double ss = 0;
    for (double v : x) ss += (v - s.mean) * (v - s.mean);
    s.sd = x.size() > 1 ? std::sqrt(ss / static_cast<double>(x.size() - 1)) : 0.0;
    s.min = x.front();
    s.max = x.back();
    s.p05 = Percentile(x, 0.05);
    s.p25 = Percentile(x, 0.25);
    s.p50 = Percentile(x, 0.50);
    s.p75 = Percentile(x, 0.75);
    s.p95 = Percentile(x, 0.95);
    return s;
}

struct Summary {
    std::vector<Shot> shots;
    Stats depth, vEnd, energyDeposited, maxCavD, maxYaw, theta;
    double exitedFraction = 0, fragmentedFraction = 0;
};

/** SplitMix64: small, fast, statistically sound for this purpose, and identical on every platform. */
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t Next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double U() { return static_cast<double>(Next() >> 11) * (1.0 / 9007199254740992.0); }  // [0, 1)
};

/** One Monte Carlo shot: shot i of a run with the given seed. RunMonteCarlo calls this for i = 0..n-1; calling it
 *  alone reproduces any single shot of a run. */
inline Shot SimulateShot(const Core& core, const ProjectileParams& p, const TissueSampler& sample, const Vec3& entry,
                         const Vec3& dir, const Options& base, uint64_t seed, int i, const Spread& spread = {}) {
    Rng seeder(seed ^ (0xA0761D6478BD642Full * (static_cast<uint64_t>(i) + 1)));
    auto rng = std::make_shared<Rng>(seeder.Next());
    ProjectileParams q = p;
    Options o = base;
    q.psi0 = Rad(spread.psi0MinDeg + (spread.psi0MaxDeg - spread.psi0MinDeg) * rng->U());
    if (spread.randomAzimuth) o.yawAzimuth = 2.0 * kPi * rng->U();
    if (spread.randomFragRoll) o.fragRoll = rng->U();
    if (spread.boneRandomness) o.rng = [rng]() { return rng->U(); };
    const Result r = core.Penetrate(q, sample, entry, dir, o);
    Shot s;
    s.psi0 = q.psi0;
    s.azimuth = o.yawAzimuth;
    s.depth = r.depth;
    s.vEnd = r.vEnd;
    s.energyDeposited = r.E0 - r.Eend;
    s.maxCavD = r.maxCavD;
    s.sMaxCav = r.sMaxCav;
    s.maxYaw = r.maxYaw;
    s.theta = r.theta;
    s.exited = r.exited;
    s.fragmented = r.fragmented;
    return s;
}

/** n shots with drawn entry yaw, azimuth, fragmentation and bone randomness. Shot i uses its own generator seeded
 *  from (seed, i), so results do not depend on evaluation order and any single shot can be reproduced alone.
 *  threads > 1 runs shots on that many std::threads; the result is identical for every thread count. The sampler
 *  must then be safe to call concurrently (samplers that only read shared data, like io::LayerSampler, are). */
inline Summary RunMonteCarlo(const Core& core, const ProjectileParams& p, const TissueSampler& sample, const Vec3& entry,
                             const Vec3& dir, const Options& base, int n, uint64_t seed, const Spread& spread = {},
                             int threads = 1) {
    Summary out;
    if (n <= 0) return out;
    out.shots.resize(static_cast<size_t>(n));
    threads = std::max(1, std::min(threads, n));
    if (threads == 1) {
        for (int i = 0; i < n; ++i) out.shots[static_cast<size_t>(i)] = SimulateShot(core, p, sample, entry, dir, base, seed, i, spread);
    } else {
        std::vector<std::thread> pool;
        pool.reserve(static_cast<size_t>(threads));
        std::vector<std::exception_ptr> errors(static_cast<size_t>(threads));
        for (int t = 0; t < threads; ++t) {
            pool.emplace_back([&, t]() {
                try {
                    for (int i = t; i < n; i += threads)
                        out.shots[static_cast<size_t>(i)] = SimulateShot(core, p, sample, entry, dir, base, seed, i, spread);
                } catch (...) {
                    errors[static_cast<size_t>(t)] = std::current_exception();
                }
            });
        }
        for (std::thread& th : pool) th.join();
        for (const std::exception_ptr& e : errors)
            if (e) std::rethrow_exception(e);
    }
    std::vector<double> depth, vEnd, e, cav, yaw, theta;
    for (const Shot& s : out.shots) {
        depth.push_back(s.depth);
        vEnd.push_back(s.vEnd);
        e.push_back(s.energyDeposited);
        cav.push_back(s.maxCavD);
        yaw.push_back(s.maxYaw);
        theta.push_back(s.theta);
        out.exitedFraction += s.exited ? 1.0 : 0.0;
        out.fragmentedFraction += s.fragmented ? 1.0 : 0.0;
    }
    out.depth = Describe(depth);
    out.vEnd = Describe(vEnd);
    out.energyDeposited = Describe(e);
    out.maxCavD = Describe(cav);
    out.maxYaw = Describe(yaw);
    out.theta = Describe(theta);
    out.exitedFraction /= n;
    out.fragmentedFraction /= n;
    return out;
}

// ---------------------------------------------------------------- sensitivity

/** A model constant that Sensitivity() can perturb, with its confidence label (as in constants.h). */
struct Factor {
    const char* name;
    double Constants::*member;
    const char* label;
};

/** The constants of the penetration model (bone, skull and damage constants do not affect Penetrate's
 *  depth/energy/cavity outputs except through bone contact, and are listed separately in constants.h). */
inline const std::vector<Factor>& PenetrationFactors() {
    static const std::vector<Factor> f = {
        {"cdSphere", &Constants::cdSphere, "CALIBRATED"},
        {"cdRound", &Constants::cdRound, "ESTIMATE"},
        {"cdFlat", &Constants::cdFlat, "ESTIMATE"},
        {"cdSpitzer", &Constants::cdSpitzer, "CALIBRATED"},
        {"cdHP", &Constants::cdHP, "ESTIMATE"},
        {"cdSide", &Constants::cdSide, "CALIBRATED"},
        {"cdBase", &Constants::cdBase, "ESTIMATE"},
        {"pCav", &Constants::pCav, "CALIBRATED"},
        {"kLift", &Constants::kLift, "CALIBRATED"},
        {"sideAreaFactor", &Constants::sideAreaFactor, "ESTIMATE"},
        {"fragYaw", &Constants::fragYaw, "ESTIMATE"},
        {"boneYawKickMax", &Constants::boneYawKickMax, "ESTIMATE"},
    };
    return f;
}

struct Output {
    const char* name;
    double (*of)(const Result&);
};
inline const std::vector<Output>& DefaultOutputs() {
    static const std::vector<Output> o = {
        {"depth", [](const Result& r) { return r.depth; }},
        {"energy_deposited", [](const Result& r) { return r.E0 - r.Eend; }},
        {"max_cavity_diameter", [](const Result& r) { return r.maxCavD; }},
        {"residual_velocity", [](const Result& r) { return r.vEnd; }},
    };
    return o;
}

struct SensitivityRow {
    std::string factor, label;
    double base = 0;                   // value of the constant
    std::vector<double> elasticity;    // per output: (y+ − y−) / (2·step·y0); NaN if y0 = 0
    std::vector<double> yMinus, yPlus; // per output at (1 − step)·k and (1 + step)·k
};

/** One-at-a-time sensitivity: each factor is scaled by (1 ± step) with all others at their values in `core.K`.
 *  Elasticity 0.5 means a 10 % change of the constant moves the output by about 5 %. Deterministic: the base
 *  options are used as they are (set yawAzimuth/fragRoll/rng there if wanted). */
inline std::vector<SensitivityRow> Sensitivity(const Core& core, const ProjectileParams& p, const TissueSampler& sample,
                                               const Vec3& entry, const Vec3& dir, const Options& o, double step = 0.1,
                                               const std::vector<Factor>& factors = PenetrationFactors(),
                                               const std::vector<Output>& outputs = DefaultOutputs()) {
    std::vector<SensitivityRow> rows;
    const Result r0 = core.Penetrate(p, sample, entry, dir, o);
    for (const Factor& f : factors) {
        SensitivityRow row;
        row.factor = f.name;
        row.label = f.label;
        row.base = core.K.*(f.member);
        Core lo = core, hi = core;
        lo.K.*(f.member) = row.base * (1.0 - step);
        hi.K.*(f.member) = row.base * (1.0 + step);
        const Result rl = lo.Penetrate(p, sample, entry, dir, o);
        const Result rh = hi.Penetrate(p, sample, entry, dir, o);
        for (const Output& out : outputs) {
            const double y0 = out.of(r0), ym = out.of(rl), yp = out.of(rh);
            row.yMinus.push_back(ym);
            row.yPlus.push_back(yp);
            row.elasticity.push_back(y0 != 0.0 ? (yp - ym) / (2.0 * step * y0) : std::nan(""));
        }
        rows.push_back(row);
    }
    return rows;
}

}  // namespace mc
}  // namespace wb
