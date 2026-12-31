# Changelog

All notable changes to Cherimoya are documented here. Each release's notes are taken from its
`## [X.Y.Z]` section (release candidates use the section of the version they are a candidate for).
New entries go under `## [Unreleased]`; `tools/ci/bump-version.sh` turns them into a version section.

## [Unreleased]

- Added more ways to sort the library in the desktop header and the Big Picture menu: reverse
  directions for name, play time, size and compatibility, plus sorting by console (Switch 2 or
  Switch 1 first) and by file type. Compatibility sorts are disabled until **Show Compatibility
  Badges** is enabled.
- Synced with upstream Lichii `nx2` through `203829e9`, bringing the opt-in **VTX-HLE** Switch 2
  graphics path, the new **Graphics path** setting, NVIDIA pipeline preloading, optional **LSFG
  3.1/4.0** Lossless Scaling frame generation on Windows and Linux, per-game network blocking,
  Discord game-cover presence, screenshot notifications, NUP/Jamboree and Mii fixes, macOS Big
  Picture full-screen settings, library context menus during verification, settings import
  recovery, public room retries, improved Vulkan startup error and GPU selection guidance,
  selected-update labels in the game list, mouse-panning validation, saved library artwork for
  shortcuts, Docked/FPS status-bar buttons, lower-overhead Dynarmic x64 code and improved CPU/GPU
  thread pinning, shader/texture cache improvements, player replies to bug-report answers, safer
  installed NCA replacement, and many other emulation, renderer, input, kernel and networking
  improvements.
- Added **Save icon for this PC only** for NUP and NX game files, so custom icons can be kept
  outside the game file; resetting custom artwork now restores the game's own or fallback icon.
- NUP updates are now listed individually in Add-ons, so each bundled update can be switched off
  separately.
- Shader precompilation now reads NDSR upscaler packs (including Donkey Kong Bananza) and
  improves NVIDIA compute precache for Kirby Air Riders and Ocarina of Time.
- Bug reports can request extra GPU-load samples after a manual frame capture when the previous
  10 seconds have none, and record the sampling window in `bundle.json`.
- Web API URLs without a scheme now use HTTPS, room packets and player tokens are validated, and
  broken pipe errors no longer end the process.
- Fixed a broad set of upstream issues across shader translation, Vulkan rendering, texture and
  buffer caching, kernel/IPC, HLE services, input and the Arm64 JIT.

## [1.0.0] - 2026-12-25

- Rebranded Lichii as Cherimoya with new logo, wordmark and app artwork/icons across desktop,
  macOS, Android and the bug-report site, and updated metadata, About links, documentation and the
  warning about unofficial websites and downloads.
- Bundled the RomConverto tool with Windows, Linux (x64 and ARM64) and macOS (x64 and ARM64)
  desktop releases and added **Tools → RomConverto...** to launch the bundled copy. The action is
  disabled while a game is running, and the Windows uninstaller removes the helper.
- Fixed Linux AppImage startup so Qt loads its configuration and plugins from inside the AppImage
  instead of looking for them on the host.
- Added opt-in Compatibility Badges, off by default. When **Show Compatibility Badges** is enabled,
  library titles are looked up on the Cherimoya compatibility website and uniquely matched games
  show status pills on library tiles and list rows, with the status summary, median report outcome,
  report count and best known setup in a tooltip. Matched games also gain a **View compatibility
  page** action. Matching uses normalized titles, never Nintendo title IDs; lookups and results
  are session-only, and turning the setting off aborts pending requests, clears cached results and
  removes the badges.
- Added compatibility filtering and sorting to the desktop library header and the Big Picture menu.
  When **Show Compatibility Badges** is enabled, the library can be filtered by All games, Playable,
  Ingame, Boots, Nothing or Hide untested, and sorted best-first through Perfect, Playable, Runs,
  Loads, Unplayable, Untested and unmatched games, with titles as the tie-breaker. Filtering and
  sorting update as lookup results arrive. Turning badges off disables these controls, clears the
  filter and resets a compatibility sort.
- Added **Launch in safe mode** and **Reset game settings** to game menus and recovery cards. Safe
  mode skips mods, cheats, LayeredFS, per-game overrides, custom shaders and GPU layer settings,
  disables implicit Vulkan layers and prevents configuration changes from being saved for the
  session. Reset game settings removes a game's custom configuration after confirmation.
- Added new overview sections to Settings → Diagnostics. A **This PC** section shows the GPU
  driver, Vulkan device and API version, firmware version and key files, plus a **Create bug
  bundle** action. A **Shader caches** section lists saved per-game shader caches with their game
  titles and sizes.
- Improved keyboard and screen-reader accessibility across the interface. Enter activates choice
  rows, cards, buttons and custom controls (modified Enter is ignored), segmented controls support
  arrow-key navigation, and controls, sliders, status indicators, game filters, screenshot previews
  and recovery cards have screen-reader labels and descriptions. These improvements cover the main
  window, library, Big Picture, settings, mod store, NUP dialogs, save management, input and
  per-game settings, profiles, startup prompts, in-game menus and Nextendo Live.
- Added **Join The Discord** to the Help menu, opening the Cherimoya community Discord invite in the
  browser. Help links to the Mods Page, User Handbook and Discord now explain that they open in
  the browser.
- Release builds now use the version from `VERSION` as their title (for example `Cherimoya 1.0.0`),
  are published as regular GitHub releases, and automatically include the matching `CHANGELOG.md`
  section under **Changes** in their release notes. The `build-N` tag remains unchanged for the
  updater, and nightly builds remain pre-releases.
- Refreshed translations for the new and changed strings across all supported languages.
