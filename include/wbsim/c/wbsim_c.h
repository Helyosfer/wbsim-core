/* SPDX-License-Identifier: MIT
 * wbsim/c/wbsim_c.h — Stable C interface to wbsim-core (shared library `wbsim_c`).
 * Part of wbsim-core. Units: SI. Background: docs/BINDINGS.md.
 *
 * The C++ library is header-only; this interface is compiled into a small shared library so that C programs and
 * other languages (Python via ctypes, R, Julia, C#, ...) can use the model without a C++ compiler.
 *
 * Conventions
 *  - Functions that can fail return WBSIM_OK (0) or a negative WBSIM_E_* code. They never throw or abort.
 *  - Error messages are written to the caller's buffer `err` (always NUL-terminated if errlen > 0; may be NULL).
 *  - Strings returned through `char** out` are allocated by the library; free them with wbsim_string_free().
 *  - A scenario handle is immutable after creation; it may be run from several threads at once.
 *  - Structs only grow at the end; WBSIM_C_ABI_VERSION changes when an existing layout or signature changes.
 */
#ifndef WBSIM_C_H
#define WBSIM_C_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(WBSIM_C_BUILDING)
#define WBSIM_C_API __declspec(dllexport)
#else
#define WBSIM_C_API __declspec(dllimport)
#endif
#elif defined(__GNUC__)
#define WBSIM_C_API __attribute__((visibility("default")))
#else
#define WBSIM_C_API
#endif

#define WBSIM_C_ABI_VERSION 1

#ifdef __cplusplus
extern "C" {
#endif

enum {
    WBSIM_OK = 0,
    WBSIM_E_INVALID_ARGUMENT = -1, /* NULL pointer, unknown preset, out-of-range number */
    WBSIM_E_INVALID_SCENARIO = -2, /* the scenario JSON was rejected (message names the field) */
    WBSIM_E_INTERNAL = -3          /* unexpected failure (e.g. out of memory) */
};

/** Opaque, immutable description of one shot into a layered target. */
typedef struct wbsim_scenario wbsim_scenario;

/** Summary of one shot. */
typedef struct wbsim_result {
    double impact_velocity_m_s;
    double impact_energy_j;
    double penetration_depth_m; /* path length in tissue */
    double residual_velocity_m_s;
    double residual_mass_kg;
    double energy_deposited_j;
    double max_temporary_cavity_diameter_m;
    double max_cavity_depth_m; /* path position of the largest temporary cavity */
    double max_yaw_deg;
    double cumulative_deflection_deg;
    double permanent_cavity_volume_m3;
    double expansion_ratio;
    int32_t exited;
    int32_t fragmented;
    int32_t bone_events;
    int32_t segments;
} wbsim_result;

/** One record of the path profile. */
typedef struct wbsim_step {
    double path_m;
    double velocity_m_s;
    double yaw_deg;
    double force_n; /* = energy deposited per metre (J/m) */
    double temporary_cavity_radius_m;
    double crush_area_m2;
    int32_t layer; /* index of the layer, -1 if none */
    int32_t reserved;
} wbsim_step;

/** Distribution summary (percentiles by linear interpolation, Hyndman–Fan type 7). */
typedef struct wbsim_stats {
    double mean, sd, min, p05, p25, p50, p75, p95, max;
} wbsim_stats;

/** Monte Carlo summary (docs/UNCERTAINTY.md). */
typedef struct wbsim_mc_summary {
    int32_t runs;
    int32_t reserved;
    wbsim_stats penetration_depth_m;
    wbsim_stats energy_deposited_j;
    wbsim_stats max_temporary_cavity_diameter_m;
    wbsim_stats residual_velocity_m_s;
    wbsim_stats max_yaw_deg;
    wbsim_stats cumulative_deflection_deg;
    double exited_fraction;
    double fragmented_fraction;
} wbsim_mc_summary;

/* ---- version and presets ---- */
WBSIM_C_API int wbsim_abi_version(void);     /* WBSIM_C_ABI_VERSION of the library */
WBSIM_C_API const char* wbsim_version(void); /* library version, e.g. "0.1.0" */
WBSIM_C_API int wbsim_projectile_count(void);
WBSIM_C_API const char* wbsim_projectile_name(int index); /* NULL if out of range */
WBSIM_C_API const char* wbsim_projectile_description(int index);
WBSIM_C_API int wbsim_tissue_count(void);
WBSIM_C_API const char* wbsim_tissue_name(int index);

/* ---- scenarios ---- */
/** Parses a scenario (docs/SCENARIOS.md). Returns NULL and writes the reasons to err on failure. */
WBSIM_C_API wbsim_scenario* wbsim_scenario_from_json(const char* json, char* err, size_t errlen);
/** A homogeneous block: preset projectile (velocity <= 0: the preset's) into `length` metres of a preset tissue. */
WBSIM_C_API wbsim_scenario* wbsim_scenario_block(const char* projectile, double velocity_m_s, const char* tissue,
                                                 double length_m, char* err, size_t errlen);
WBSIM_C_API void wbsim_scenario_free(wbsim_scenario* scenario);
/** The scenario with every preset expanded, as JSON. */
WBSIM_C_API int wbsim_scenario_to_json(const wbsim_scenario* scenario, char** out_json);

/* ---- running ---- */
WBSIM_C_API int wbsim_run(const wbsim_scenario* scenario, wbsim_result* out);
/** Full result as JSON (per-layer energy, bone events, segments; the trace if record_every > 0). */
WBSIM_C_API int wbsim_run_json(const wbsim_scenario* scenario, char** out_json);
/** Path profile with one record every `every` steps (>= 1). Writes at most `capacity` records to `out` (may be NULL
 *  with capacity 0) and returns the total number of records, or a negative error code. */
WBSIM_C_API int wbsim_profile(const wbsim_scenario* scenario, int every, wbsim_step* out, int capacity);
/** Monte Carlo scatter: `runs` shots (1..1000000) with `seed`, on `threads` threads (result independent of it). */
WBSIM_C_API int wbsim_monte_carlo(const wbsim_scenario* scenario, int runs, uint64_t seed, int threads,
                                  wbsim_mc_summary* out);

WBSIM_C_API void wbsim_string_free(char* s);

#ifdef __cplusplus
}
#endif

#endif /* WBSIM_C_H */
