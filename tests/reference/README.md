# Upstream reference copies (cross-check harness only)

The files in `upstream/` are **verbatim copies** from the `src/` directory
of Blobby Volley 2 v1.1.1
(https://github.com/danielknobe/blobbyvolley2), licensed GPL-2.0-or-later.
They exist solely so `tests/unit/reference_test.cpp` can run the *original*
float `PhysicWorld::step` beside the ported fixed-point `blobby64::Physics`
over seeded random inputs and report the maximum deviation. The upstream
physics subset compiles without desktop SDK dependencies. `shims.cpp` supplies
`BlobbyDebug`'s object counters.

These copies are used by the native tests. Preserve the upstream files and
license headers when updating the reference.
