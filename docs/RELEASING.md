# Releasing

Releases are cut by the maintainer. Automation prepares a draft; a person publishes it.

1. Make sure `main` is green in CI.
2. Set the version in `include/wbsim/version.h` (single source of truth) and the matching values in
   `pyproject.toml` and `CITATION.cff`, and give the `CHANGELOG.md` section its date. `ctest` checks that they agree
   (`version_consistent`).
3. Write the release notes in `docs/releases/vX.Y.Z.md`.
4. Tag and push: `git tag -a vX.Y.Z -m "wbsim-core X.Y.Z" && git push origin vX.Y.Z`.
5. The `release` workflow checks that the tag matches `version.h`, builds and tests with warnings as errors, and
   creates a **draft** release with the source archives, the single header `wbsim-X.Y.Z.h` and `SHA256SUMS`.
6. Review the draft on GitHub and publish it.

Optional, after the tag exists:

- **vcpkg**: `packaging/vcpkg/wbsim-core` is a draft port. Run
  `vcpkg install wbsim-core --overlay-ports=packaging/vcpkg`, put the SHA512 it reports into `portfile.cmake`, and
  submit the port to microsoft/vcpkg.
- **Conan**: `conan create packaging/conan --version X.Y.Z` builds and tests the recipe from the checkout (verified for
  0.2.0). For conan-center-index, change `export_sources` to download the release archive.
- **PyPI**: `pip wheel .` builds a wheel for the current platform; publishing wheels for all platforms needs a
  cibuildwheel workflow (not set up yet).
