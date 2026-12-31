<!--
# SPDX-FileCopyrightText: Copyright 2025 Eden Emulator Project
# SPDX-License-Identifier: GPL-3.0-or-later

# SPDX-License-Identifier: GPL-2.0-or-later
-->

<h2 align="center"> Cherimoya has no official website </h2>

> [!CAUTION]
> **Cherimoya has no official website.** The only site run by this project is the **game compatibility website, [placeholder.net](https://placeholder.net)**, for compatibility reports only. Download Cherimoya **only** from this repository's [releases page](https://github.com/7some/Cherimoya/releases). Any other "Cherimoya" website or download **(such as cherimoya.com, cherimoya.net, cherimoya.org, cherimoya.de, cherimoya.ru, or cherimoya.xyz)** is not ours and may possibly contain malware.

<p align="center">
  <img src="dist/branding/cherimoya_logo.png" alt="Cherimoya" width="600">
</p>

# Cherimoya

[![Total downloads](https://img.shields.io/github/downloads/7some/Cherimoya/total)](https://github.com/7some/Cherimoya/releases) [![Latest release downloads](https://img.shields.io/github/downloads/7some/Cherimoya/latest/total)](https://github.com/7some/Cherimoya/releases) [![Latest release](https://img.shields.io/github/v/release/7some/Cherimoya)](https://github.com/7some/Cherimoya/releases)

Cherimoya is an experimental, open-source Nintendo Switch and Switch 2 emulator written in C++, Kotlin, Python, and Go. It builds on Lichii, Eglantine, Eden, Yuzu and Sudachi, preserving their contributions while developing this fork's game compatibility and renderer fixes.

This is an independent fork, not an official release of those upstream projects. Cherimoya is not affiliated with Nintendo Co., Ltd.

Visit the [Cherimoya game compatibility website](https://placeholder.net) to find games and compare community compatibility reports.

## Downloads and setup

Download Cherimoya only from this repository's [releases page](https://github.com/7some/Cherimoya/releases). Cherimoya has no other download site: archives offered elsewhere, such as cherimoya.com, cherimoya.net, cherimoya.org, cherimoya.de, cherimoya.ru, and cherimoya.xyz, are not built by this project.

Linux AArch64/ARM64 now ships only the standard AppImage and tarball. If no update appears on an older AArch64/ARM64 PGO build, download the standard AArch64/ARM64 package from the releases page.

On Windows, extract the entire build archive and run **lichii.exe**. Use homebrew you have permission to run, or your own games and system files dumped from a console you own, where permitted by applicable law. Games, keys and firmware are not included. The project does not provide download sources for them. Owning a console or game does not by itself establish permission to bypass access controls or redistribute its files.

### Existing saves and settings

Cherimoya uses its own profile: `%APPDATA%\lichii` on Windows, and the `lichii` directories under `$XDG_DATA_HOME`, `$XDG_CONFIG_HOME` and `$XDG_CACHE_HOME` on Linux and macOS. Without XDG overrides, these are `~/.local/share/lichii`, `~/.config/lichii` and `~/.cache/lichii`. An existing portable `user/` directory still takes priority and is not imported or changed by the wizard.

On the first non-portable GUI launch, Cherimoya offers to import Eden and other detected emulator profiles. Back up `%APPDATA%\eden` first on Windows, or the old data, config and cache directories on Unix, and close the source emulator. Choose **Keep Old Data** to copy without changing the source, then check your saves and relaunch. Existing destination data is retained in backup directories rather than merged. Move also retains a source backup until you remove it yourself; Link deliberately shares settings and saves. Paths outside the imported data root remain shared and unchanged. An interrupted import offers recovery on the next launch. `eden-cli`, including `--help` and `--version`, refuses to initialize configuration until you import or explicitly choose **Start fresh** in the GUI.

## Compatibility and issue reports

Compatibility and performance vary by game, hardware and driver. Rendering errors, stutters and crashes remain possible. Passing automated tests does not establish that a game renders correctly, and this project makes no universal frame-rate guarantee.

Browse [community compatibility reports](https://lichii.zortos.me/reports) for results with each player's build and setup.

Desktop reporting requires you to play and stop a Switch 2 game, then right-click that game and choose **Submit compatibility report**. Only the latest session in the current Cherimoya process is eligible.

Confirm the matching website catalog entry and review the editable machine, game, setup, and enabled add-on details prefilled where available. Check the public preview and give explicit consent before submitting. Nothing uploads automatically, and the native v1 reporter does not read or upload logs or files.

When [reporting an issue](https://github.com/7some/Cherimoya/issues), include:

- The exact build, game version, CPU, GPU and driver version.
- Relevant settings and steps to reproduce the problem.
- A screenshot and the log from the affected session, after checking it for personal information.

Do not upload game files, keys, firmware or private account information. Bug bundles, GPU traces, shader dumps, pipeline caches and crash dumps can also contain game data. Do not attach them to public reports; ask a maintainer for handling instructions before sharing them. Plain-text logs should be checked for sensitive information before posting.

## Building and contributing

See the [build guide](docs/Build.md), [user documentation](docs/user/README.md) and [coding guidelines](docs/Coding.md). Some inherited documentation and internal build target names still use upstream names. The GUI build target is `lichii`; its output is `lichii.exe` on Windows and `lichii` on other desktop platforms.

Keep changes focused and distinguish code-level checks from actual gameplay testing.

## Sponsors

<table>
<tbody>
<tr>
<td align="center" width="96"><a href="https://exa.ai/?utm_source=github&utm_medium=readme&utm_campaign=oss_builder_grant&utm_content=oss_122ef0357840dd2d60ee9cf609547bd3"><img src="https://exa.imgix.net/site/brand/exa-mark-email.png" alt="Exa logo" height="64"></a></td>
<td>

Sponsored by **Exa**, the search engine for AI. [Try Exa Search →](<https://exa.ai/?utm_source=github&utm_medium=readme&utm_campaign=oss_builder_grant&utm_content=oss_122ef0357840dd2d60ee9cf609547bd3>)

</td>
</tr>
</tbody>
<tbody>
<tr>
<td align="center" width="96"><a href="https://capy.ai/"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/sponsors/capy-dark.svg"><img src=".github/sponsors/capy-light.svg" alt="Capy.ai logo" width="64" height="64"></picture></a></td>
<td>

Sponsored by **Capy.ai**, agent swarms for engineering teams. [Try&nbsp;Capy.ai&nbsp;→](https://capy.ai/?ref=01M396BN40QAHYGX2VBRTY5RXN)

</td>
</tr>
</tbody>
<tbody>
<tr>
<td align="center" width="96"><a href="https://instabox.sh/"><picture><source media="(prefers-color-scheme: dark)" srcset=".github/sponsors/instabox-dark.svg"><img src=".github/sponsors/instabox-light.svg" alt="InstaBox logo" width="64" height="64"></picture></a></td>
<td>

Sponsored by **InstaBox**, cloud computers and GPU sandboxes for AI agents. [Try&nbsp;InstaBox&nbsp;→](https://go.instabox.sh/zortos)

</td>
</tr>
</tbody>
</table>

## Support Cherimoya

Cherimoya is free and stays free. If you want to help, you can donate in crypto. Donations help pay for the AI tools and build machines used to develop this open-source project faster.

**Solana (SOL)**
```text
Bch3Q7SjzHwUoRDAruPfoxxsdiNCpV5Fi5nrERrNuoi1
```

**Ethereum (ETH)**
```text
0x2Ce1B92C41210e92565C0db055Ca1148893aD10F
```

**Polygon**
```text
0x2Ce1B92C41210e92565C0db055Ca1148893aD10F
```

**Ravencoin**
```text
R9sihbx8c8LrmMgSzwg78ZZog5DW7iTdz7
```

Send each coin on its matching network. Coins sent on the wrong network *can not* be recovered.

> [!NOTE]
> Donations are voluntary gifts and are non-refundable. A donation does not buy any product, service, perk, early access, exclusive build, priority support or say in the project. Every release stays free and public for everyone.

## Credits and license

Cherimoya inherits the work of the Lichii, Eglantine, Eden, Yuzu and Sudachi projects and their contributors, including Eglantine's original developer Camille LaVey. Upstream attribution and third-party license obligations continue to apply.

See [LICENSE.txt](LICENSE.txt) and the source files for applicable license terms.

Windows and Linux builds with LSFG 4.0 use [LSFG4-VK by AreChen](externals/lsfg4-vk/README.md)
under GPLv3 only. Its [third-party notices](externals/lsfg4-vk/NOTICE.md) cover the
DXVK translator (zlib), [Khronos SPIR-V headers](externals/lsfg4-vk/third_party/dxbc/Khronos.txt)
and PicoSHA2 (MIT). Lossless Scaling is sold separately.
