# Security Policy

## Supported versions

Only the latest release receives fixes.

## Reporting a vulnerability

wbsim-core is a header-only numerical library with no I/O, networking or parsing in the core. The most likely issues are numerical (non-terminating loops, NaN propagation, out-of-bounds access with unusual inputs) or in the `wbsim-shot` command-line tool.

Please report security issues privately through [GitHub Security Advisories](https://github.com/Helyosfer/wbsim-core/security/advisories/new) rather than a public issue. Include a minimal reproducer (projectile, tissue, options). You should get a first response within 7 days.
