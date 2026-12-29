ASURA'S WRATH FOR PLAYSTATION 5
1.2.0 by BlueXan

This native PS5 port includes no game files from the disc.



WHAT YOU NEED

* Your own Xbox 360 World release (43430817) as an unpacked .iso. Leave
  out the Xbox title update.
* A PS5 with homebrew access to /data, kstuff for your firmware,
  ShadowMountPlus and an ELF loader on port 9021. On 14.xx use the loader
  from your jailbreak. On 14.40 and 14.42 use ShadowMountPlus 1.7 beta 13a
  or newer.
* Allow 8.7 GB for the game or about 12 GB with all five DLC packs, plus
  the files you install from. The PS5 reserves about 86 GB for itself.

The base PS5 was tested on 14.42. Firmware 12.00 to 14.40 and PS5 Pro are
untested. Support below 12.00 is unknown. Above 14.42 the install helper
needs an update.


INSTALL

1. Copy PPSA43817 to /data/homebrew/ on the PS5.
2. Copy the ISO and any DLC packages to /data/asura/install/. Any file
   names work. For later DLC, copy it there and open Content.
3. Launch the app. Press Cross to open Home, then Cross for Install. It
   checks each game file and installs recognised packages.
4. All source files are ticked for deletion. Choose Keep all if these are
   your only copies.
5. Choose whether to install textures, then select Play on Home.


OPTIONAL 4K TEXTURES

Choose Yes for one download covering the game and your installed DLC. The
app checks each texture as it installs. Choose Not now to play without the
pack. The app asks once unless the pack or your DLC changes. You can also
open Content > 4K textures later.

The full download is 24.4 GB or 30.5 GB with all DLC. The textures take
36.7 GB on the PS5 or 46.6 GB with all DLC. Allow another 2.42 GB
during installation. The prompt includes this extra space. All of it
comes on top of the 86 GB the PS5 keeps for itself.

To pause, press Circle on Home during the download and confirm Stop.
Choose Content > 4K textures > Resume to continue. The installer keeps
verified files.

For USB, put list.txt and all .bxp files together in BlueXan/textures/ at
the root of the drive. Open Content > 4K textures. On the download prompt,
press Square to tick Use USB instead, then Cross for Yes. If only Use USB
appears, select it and choose Install.

To remove the pack and paused downloads, highlight 4K textures under
Content, press Square for Remove 4K textures and confirm. Your game and
saves stay in place.


MENUS

L1 and R1 switch between Home, Content, Saves, Settings and Credits. Cross
opens a section. Circle goes back. Saves holds one backup. Back up
replaces the last one. Restore replaces your current progress.

New installs default to 4K with a 60 fps limit. Settings has five groups.

* Picture includes Sharp interface, on by default. Turn it off for the
  original menus, lettering and prompts while keeping the other 4K
  textures.
* Speed controls frame rate, counter and blur.
* Controller covers button pictures, vibration and stick response.
* Game includes language and Skip logos. This now defaults to on and skips
  the logos and autosave notice. Saved choices carry over.
* App controls update checks.

During play, L1 + R1 + touch pad opens settings without pausing. L1 and R1
change groups. Circle returns to play. Reopen the app for options marked
Needs a restart.


UPDATE

Choose Update, then Close and install. Wait for the console message before
reopening. To check manually, select the version under Content.
RecompStore updates its own copies.

From 1.0.0 beta 1, close the app and copy the new PPSA43817 over the old
one in /data/homebrew/. Your game, DLC, settings and saves stay in
/data/asura/.


HELP

* If the app closes without a log, check access to /data. If the helper
  fails to start, check the ELF loader on port 9021.
* If you only see Use USB, set Settings > App > Look for updates to At
  start and reopen the app online.
* For up to 120 fps, use a 120 Hz TV and HDMI input. Set the PS5's 120 Hz
  output to Automatic, choose 120 fps under Speed and reopen the app. If
  4K drops out, choose 60 fps.

Report problems with your console model, firmware, settings and
/data/asura/asura.log. After one restart, use /data/asura/asura.prev.log.


REMOVE THE APP

Delete /data/homebrew/PPSA43817. Your save and backup are both in
/data/asura/user/. Keep a copy elsewhere before deleting /data/asura/.


THANKS AND LICENCE

PauloUbirajara for Asura's Wrath Recompiled and its renderer, mihawk-99
for the PS5 Vulkan driver, holdmysocks for the first ReXGlue port to PS5,
the ReXGlue, Xenia and hedge-dev teams, and the PS5 homebrew scene.
Claude by Anthropic and Astra by OpenAI helped with the port.
See Credits on the start screen for the full list.

The separate 4K pack uses these upscaling models.

Real-ESRGAN x4plus and x4plus-anime (BSD 3-Clause)
https://github.com/xinntao/Real-ESRGAN
4x-PBRify V4 by Kim2091 (CC0 1.0)
https://openmodeldb.info/models/4x-PBRify-UpscalerV4
SeedVR2 by ByteDance (Apache 2.0)
https://github.com/ByteDance-Seed/SeedVR

The port is free software under GPL-3.0. See the licenses folder and
the source code on the project's GitHub page.
Made by fans. Not connected with Capcom, CyberConnect2 or Sony.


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
