# Asura's Wrath for PlayStation 5

Version 1.2.0 by BlueXan is a native PS5 port of [Asura's Wrath Recompiled](https://github.com/PauloUbirajara/asuras-wrath-recomp) v0.5.1.

The Xbox 360 code runs on the PS5 processor with Vulkan graphics. No disc files are included.

![Asura in Episode 3, captured on a PlayStation 5](.github/images/episode-3-asura.jpg)

![A dark scene in Episode 3, captured on a PlayStation 5](.github/images/episode-3-dark.jpg)

<a href="https://recompstore.com/game/PPSA43817"><img src=".github/images/recompstore-badge.svg" alt="Get it on RecompStore" height="56"></a>

You can also **[download the latest version](https://github.com/Blue-Xan/asuras-wrath-ps5/releases)** here on GitHub.

## What you need

* Your own Xbox 360 World release (43430817) as an unpacked `.iso`. Leave out the Xbox title update.
* A PS5 with homebrew access to `/data`, kstuff for your firmware, [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) and an ELF loader on port 9021. On 14.xx use the loader from your jailbreak. On 14.40 and 14.42 use ShadowMountPlus 1.7 beta 13a or newer.
* Allow 8.7 GB for the game or about 12 GB with all five DLC packs, plus the files you install from. The PS5 reserves about 80 GB for itself.

The base PS5 was tested on 14.42. Firmware 12.00 to 14.40 and PS5 Pro are untested. Support below 12.00 is unknown. Above 14.42 the install helper needs an update.

## Install

1. Copy `PPSA43817` to `/data/homebrew/` on the PS5.
2. Copy the ISO and any DLC packages to `/data/asura/install/`. Any file names work. For later DLC, copy it there and open **Content**.
3. Launch the app. Press Cross to open **Home**, then Cross for **Install**. It checks each game file and installs recognised packages.
4. All source files are ticked for deletion. Choose **Keep all** if these are your only copies.
5. Choose whether to install textures, then select **Play** on **Home**.

## Optional 4K textures

Choose **Yes** for one download covering the game and your installed DLC. The app checks each texture as it installs. Choose **Not now** to play without the pack. The app asks once unless the pack or your DLC changes. You can also open **Content > 4K textures** later.

The full download is 24.4 GB or 30.5 GB with all DLC. The textures take 36.7 GB on the PS5 or 46.6 GB with all DLC. Allow another 2.42 GB during installation. The prompt includes this extra space. All of it comes on top of the 86 GB the PS5 keeps for itself.

To pause, press Circle on **Home** during the download and confirm **Stop**. Choose **Content > 4K textures > Resume** to continue. The installer keeps verified files.

For **USB**, put `list.txt` and all `.bxp` files together in `BlueXan/textures/` at the root of the drive. Open **Content > 4K textures**. On the download prompt, press Square to tick **Use USB instead**, then Cross for **Yes**. If only **Use USB** appears, select it and choose **Install**.

To **remove** the pack and paused downloads, highlight **4K textures** under **Content**, press Square for **Remove 4K textures** and confirm. Your game and saves stay in place.

## Menus

L1 and R1 switch between **Home**, **Content**, **Saves**, **Settings** and **Credits**. Cross opens a section. Circle goes back. The PS5 enlarges the background paintings from your copy of the game. **Saves** holds one backup. **Back up** replaces the last one. **Restore** replaces your current progress.

New installs default to 4K with a 60 fps limit. **Settings** has five groups.

* **Picture** includes **Sharp interface**, on by default. Turn it off for the original menus, lettering and prompts while keeping the other 4K textures.
* **Speed** controls frame rate, counter and blur.
* **Controller** covers button pictures, vibration and stick response.
* **Game** includes language and **Skip logos**. This now defaults to on and skips the logos and autosave notice. Saved choices carry over.
* **App** controls update checks.

During play, **L1 + R1 + touch pad** opens settings without pausing. L1 and R1 change groups. Circle returns to play. Reopen the app for options marked **Needs a restart**.

## Update

Choose **Update**, then **Close and install**. Wait for the console message before reopening. To check manually, select the version under **Content**. RecompStore updates its own copies.

From 1.0.0 beta 1, close the app and copy the new `PPSA43817` over the old one in `/data/homebrew/`. Your game, DLC, settings and saves stay in `/data/asura/`.

## Help

* If the app closes without a log, check access to `/data`. If the helper fails to start, check the ELF loader on port 9021.
* If you only see **Use USB**, set **Settings > App > Look for updates** to **At start** and reopen the app online.
* For up to 120 fps, use a 120 Hz TV and HDMI input. Set the PS5's 120 Hz output to Automatic, choose 120 fps under **Speed** and reopen the app. If 4K drops out, choose 60 fps.

Report problems with your console model, firmware, settings and `/data/asura/asura.log`. After one restart, use `/data/asura/asura.prev.log`.

## Build

On Arch Linux (WSL works), as root:

    ASURA_GAME=/path/to/extracted/disc bash ps5/make_ps5.sh --install-packages

`ASURA_GAME` is the extracted disc, with `default.xex` in it. The script downloads the pinned sources and toolchains, and the shader cache of Asura's Wrath Recompiled v0.5.1, works in `/root/asura`, `/root/ps5vk` and `/root/ps5sdk`, and prints where the finished title is. `--help` lists its steps and options.

| Folder in [`ps5/`](ps5) | What is in it |
| --- | --- |
| `common/` | Files, hashes and the disc image reader, used by the title and the installer |
| `game/` | Game startup, settings, controller, sound and menus |
| `installer/` | The install helper for the game, DLC and app updates |
| `textures/` | Download, USB install, verification and removal of the optional pack |
| `shell/` | The start screen, reusable with another game's theme |
| `runtime/` | C library functions a title lacks |
| `shaders/` | Smoother motion blur, glow and skies, added to the shader cache by the build |
| `patches/` | Changes to the ReXGlue SDK, its FFmpeg and the Vulkan driver |
| `themes/`, `art/` | Pictures and fonts of the start screen and the home screen tile |

This repository is Asura's Wrath Recompiled v0.5.1 with the PlayStation 5 port added in `ps5/`. The [readme of the PC version](README-PC.md) covers everything else.

## Credits

- [PauloUbirajara](https://github.com/PauloUbirajara/asuras-wrath-recomp): Asura's Wrath Recompiled and mantra, its renderer
- [mihawk-99](https://github.com/mihawk-99/PS5_Vulkan): the RADV Vulkan driver for PlayStation 5
- [holdmysocks](https://github.com/holdmysocks/mcla-recomp): the first ReXGlue port to PlayStation 5, whose sound, controller, build and engine changes this port uses
- [ReXGlue](https://github.com/rexglue/rexglue-sdk), [Xenia](https://github.com/xenia-project/xenia), [hedge-dev](https://github.com/hedge-dev) and rexdex
- [ps5-payload-dev](https://github.com/ps5-payload-dev/sdk), EchoStretch, sleirsgoevy, drakmor, phantomptr and BlackBearReloaded
- Claude by Anthropic and Astra by OpenAI helped with the port. See **Credits** in the app for the full list.

The separate 4K pack uses these upscaling models.

* [Real-ESRGAN x4plus and x4plus-anime](https://github.com/xinntao/Real-ESRGAN) under BSD 3-Clause
* [4x-PBRify V4](https://openmodeldb.info/models/4x-PBRify-UpscalerV4) by Kim2091 under CC0 1.0
* [SeedVR2](https://github.com/ByteDance-Seed/SeedVR) by ByteDance under Apache 2.0

## Licence

The PlayStation 5 port (`ps5/`, `src/platform/platform_ps5.cpp`) and the builds made from it are [GPL-3.0](ps5/LICENSE). The rest of the project keeps its own [licence](LICENSE). The text font is Inter, under the [SIL Open Font License](ps5/themes/asura/OFL.txt). The network that enlarges the paintings is from [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN), under the [BSD 3-Clause License](ps5/shell/models/LICENSE).

*Asura's Wrath*, its logo and its artwork are © CAPCOM. This is a fan project, not connected with Capcom, CyberConnect2 or Sony.

```text
     .#.                  .#.
   .#####.              .#####.
 .#########.          .#########.
'###########'        '###########'
  '#######' .##.  .##. '#######'
    '###' .##### ######. '###'
      ' .###### #########. '
        '##### ##########'
          ###....''''###
        .########## #####.
      . '########' ######' .
    .###. '###### #####' .###.
  .#######. '##'  '##' .#######.
.###########.        .###########.
 '#########'          '#########'
   '#####'              '#####'
     '#'                  '#'

          B L U E X A N
```
