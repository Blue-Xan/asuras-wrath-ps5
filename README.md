# Asura's Wrath for PlayStation 5

A native PlayStation 5 port of [Asura's Wrath Recompiled](https://github.com/PauloUbirajara/asuras-wrath-recomp) v0.5.1, by BlueXan.

It is the Xbox 360 game's own code recompiled for the console's processor, drawn with Vulkan. It is not an emulator, and it contains none of the disc's files: you install the game from your own disc image.

![Asura in Episode 3, captured on a PlayStation 5](.github/images/episode-3-asura.jpg)

![A dark scene in Episode 3, captured on a PlayStation 5](.github/images/episode-3-dark.jpg)

**[Download the latest version](https://github.com/Blue-Xan/asuras-wrath-ps5/releases)**

## What you need

- A PlayStation 5 that runs homebrew, with kstuff, [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) and an ELF loader on port 9021
- kstuff made for your firmware: on 14.xx, one that supports 14.xx, and ShadowMountPlus 1.7 beta 13a or newer for 14.40 and 14.42
- On 14.xx, the ELF loader that comes with your jailbreak, as older separate ones may not know these firmwares
- A homebrew setup that gives games access to `/data`
- Your own disc image (`.iso`) of the World release for Xbox 360, title id 43430817
- About 12 GB free for the game and its add-ons, besides the files you install from. The PS5 keeps about 80 GB of its storage for itself, so an install can stop while the console still shows free space.

| Console and firmware | State |
| --- | --- |
| PS5, 14.42 | Tested, with ElKerninoStuff 0.1.6 |
| PS5, 12.00 to 14.40 | Expected to work, not tested yet |
| PS5, below 12.00 | Not known |
| PS5 Pro | Expected to work, not tested yet. It draws the same picture as on a PS5. |
| Newer than 14.42 | The install helper needs an update first |

If you try one that is not tested, please report how it went.

## Install

1. Copy the `PPSA43817` folder to `/data/homebrew/`. ShadowMountPlus adds it to the home screen.
2. Copy your disc image to `/data/asura/install/`. Any file name works.
3. Open the game and press Install. Every file is checked while it is copied. Afterwards you choose which of the files it came from to delete, as they are not needed to play.

Add-ons install with it: copy their package files to the same folder. They are recognised by their contents, so any file name works, in subfolders too. Add-ons you copy later are offered the next time you open the game.

## Update

The start screen tells you when there is a new version, downloads it when you agree, checks it and installs it. The old version is deleted once the new one has started. You can turn the check off in the settings. Copies installed with RecompStore are updated by the store.

From 1.0.0 beta 1, update by hand once: close the game and copy the new `PPSA43817` folder over the old one.

## The start screen

- **Home**: install and play
- **Content**: the game and the add-ons
- **Saves**: back up and restore your save
- **Settings**: resolution (720p to 4K), 30, 60 or 120 fps, a frame rate counter, upscaling, sharpness, anti-aliasing, texture filtering, effects, button pictures, vibration, stick response and language
- **Credits**

During the game, press **L1 + R1 + touch pad** to open the settings. Resolution, frame rate, the counter, upscaling, sharpness and vibration change at once; the others from the next start.

The paintings behind it are read from your own disc and enlarged on the console the first time.

## If something goes wrong

- **The game closes straight away and there is no `/data/asura/asura.log`**: your homebrew setup is not giving it access to `/data`.
- **The install helper does not start**: the ELF loader on port 9021 is not running, or does not support your firmware.
- **120 fps stays at 60**: set the console's 120 Hz output to Automatic, then close and open the game. Your TV and its HDMI port must take 120 Hz.
- **The picture is not 4K at 120 fps**: many TVs take 4K only at 60 Hz, and the console then sends a smaller picture. Choose 60 fps for 4K.

## Reporting a problem

Attach `/data/asura/asura.log`, or `/data/asura/asura.prev.log` if you have started the game again since.

## Build

On Arch Linux (WSL works), as root:

    ASURA_GAME=/path/to/extracted/disc bash ps5/make_ps5.sh --install-packages

`ASURA_GAME` is the extracted disc, with `default.xex` in it. The script downloads the pinned sources and toolchains, and the shader cache of Asura's Wrath Recompiled v0.5.1, works in `/root/asura`, `/root/ps5vk` and `/root/ps5sdk`, and prints where the finished title is. `--help` lists its steps and options.

| Folder in [`ps5/`](ps5) | What is in it |
| --- | --- |
| `common/` | Files, hashes and the disc image reader, used by the title and the installer |
| `game/` | The title: start-up, settings, controller, sound, start screen contents |
| `installer/` | The install helper, a separate payload that writes at full drive speed |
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
- Claude by Anthropic, which helped write and test the port
- Everyone else is on the credits page in the app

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
