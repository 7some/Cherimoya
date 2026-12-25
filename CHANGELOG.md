# Changelog

All notable changes to Cherimoya are documented here. Each release's notes are taken from its
`## [X.Y.Z]` section (release candidates use the section of the version they are a candidate for).
New entries go under `## [Unreleased]`; `tools/ci/bump-version.sh` turns them into a version section.

## [Unreleased]

- Added compatibility filtering and sorting to the desktop library and the Big Picture menu. When
  **Show Compatibility Badges** is enabled, the library can be filtered by Playable, Ingame, Boots,
  Nothing or Hide untested, and sorted from best to worst compatibility status. Turning badges off
  clears the filter and resets a compatibility sort.

## [1.0.0] - 2026-12-25

- Rebranded the app as Cherimoya with new artwork and icons, and updated metadata, links,
  documentation and the warning about unofficial websites.
- Added opt-in Compatibility Badges. When **Show Compatibility Badges** is enabled, library titles
  are looked up on the Cherimoya compatibility website and matching games show status pills in the
  library grid and list, with the median outcome, report count and best known setup in a tooltip.
  Matched games also gain a **View compatibility page** action.
- Added **Launch in safe mode** and **Reset game settings** to game menus and recovery cards. Safe
  mode skips mods, cheats, LayeredFS, per-game overrides, custom shaders and GPU layer settings,
  disables implicit Vulkan layers and prevents configuration changes from being saved for the
  session.
- Added a Diagnostics overview in Settings → Diagnostics. A **This PC** section shows the GPU
  driver, Vulkan device and API version, firmware version and key files, plus a **Create bug
  bundle** action. A **Shader caches** section lists saved per-game shader caches and their sizes.
- Improved keyboard and screen-reader accessibility across the interface. Enter activates choice
  rows, cards, buttons and custom controls (modified Enter is ignored), segmented controls support
  arrow-key navigation, and controls, sliders, status indicators, game filters, screenshot previews
  and recovery cards have screen-reader labels and descriptions.
- Refreshed translations for the new and changed strings across all supported languages.
