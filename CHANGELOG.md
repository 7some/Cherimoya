# Changelog

All notable changes to Cherimoya are documented here. Each release's notes are taken from its
`## [X.Y.Z]` section (release candidates use the section of the version they are a candidate for).
New entries go under `## [Unreleased]`; `tools/ci/bump-version.sh` turns them into a version section.

## [Unreleased]

- Added **TAS Benchmark** mode to the TAS menu. It runs the loaded script once from frame 0
  even when looping is enabled and reports average FPS, 1% and 0.1% lows, a frame-time graph,
  stutters by cause, pipeline/shader/JIT compilation counts, and RAM/VRAM usage. Reports are saved
  as JSON under `benchmarks/` in the TAS directory and cancel cleanly if the game is paused,
  stopped or closed.
- Benchmark results can be compared with a saved per-title baseline. The comparison warns when
  settings or hardware differ, and the results dialog provides power/performance tuning
  recommendations for pipeline stutter, memory pressure, presentation waits, frame-rate limits
  and speed-limit changes. Reports and baselines can be saved and reloaded from the dialog.
