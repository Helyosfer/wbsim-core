# Security Policy

## Supported versions

| Version | Supported |
|---|---|
| 0.2.x | yes |
| < 0.2 | no (never released) |

Fixes go into the latest minor release.

## Scope

The physics core does no I/O and no networking. Input arrives through:

- C++ structs (`ProjectileParams`, `TissueParams`, `Options`), checked by `wbsim/input_check.h`;
- JSON scenario files (`wbsim/io/json.h`, `wbsim/io/scenario.h`), parsed with a depth limit and validated field by
  field;
- the C interface (`wbsim_c`) and the Python package built on it, which never throw across the boundary;
- the command-line tools `wbsim-shot`, `wbsim-mc` and `wbsim-plot`.

Relevant issues are, for example: a crash, hang or out-of-bounds access on any input (including malformed JSON),
non-terminating integration, NaN propagating into results without an error, or memory errors in the C interface.
CI runs AddressSanitizer and UndefinedBehaviorSanitizer on the whole test suite, which includes randomized input
sweeps; the threaded Monte Carlo was checked with ThreadSanitizer when it was added.

Numerical disagreements with published data are not security issues: please open a normal issue for those.

## Reporting a vulnerability

Please report privately through [GitHub Security Advisories](https://github.com/Helyosfer/wbsim-core/security/advisories/new)
rather than a public issue. Include a minimal reproducer (scenario file, or projectile, tissue and options). You
should get a first response within 7 days.
