# AGENTS.md

Before doing anything else, read `doc/AGENTS-SHARED.md`: the Surge Synth Team rules for
agent-assisted contributions.

## This repo: sst-basic-blocks

- Header-only, under `include/sst/basic-blocks/`, in `sst::basic_blocks::<area>`.
- Surge XT, Shortcircuit XT, OB-Xf, Six Sines and others use this library as a submodule.
  Don't change existing signatures or behaviour without discussion. Add, don't alter.
- CI also builds with `SST_BASIC_BLOCKS_SIMD_OMIT_NATIVE_ALIASES=TRUE`, so use the
  `SIMD_MM` macros rather than raw `_mm_` names.
- Some headers are also available under MIT (see `README.md`). Keep each file's license
  header as it is.
- Tests: configure with `-DSST_BASIC_BLOCKS_BUILD_TESTS=TRUE`, build
  `sst-basic-blocks-test` and run it.
