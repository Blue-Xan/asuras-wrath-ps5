ASURA'S WRATH FOR PLAYSTATION 5
1.1.0

Asura's Wrath running natively on a jailbroken PlayStation 5. It is the
Xbox 360 game's own code recompiled for the console, not an emulator.
Nothing from the game's disc is included. You need your own copy.


WHAT YOU NEED

- A PS5 that runs homebrew, with kstuff for its firmware, ShadowMountPlus
  and an ELF loader on port 9021. On firmware 14.xx, use the ELF loader
  that comes with your jailbreak.
- Your own disc image of the Xbox 360 game, World release, as a plain
  image. Unpack it first if it is a zip or rar.
- About 12 GB free for the game and its add-ons, besides the files you
  install from. The PS5 keeps about 80 GB of its storage for itself, so
  leave more than that.


INSTALL

1. Copy the PPSA43817 folder to /data/homebrew/ on the console.
   ShadowMountPlus adds the game to the home screen.
2. Copy your disc image to /data/asura/install/. If you have add-ons,
   copy their packages there too. Any file names work.
3. Open the game and press Install. It installs everything it finds and
   checks every file of the game.
4. Choose which of the files it came from to delete. They are not needed
   to play.

You do not need the game's title update. This version runs without it.


UPDATE

The start screen tells you when there is a new version. Choose Update,
then Close and install. A message on the console tells you when it is
done, and the old version is deleted the next time you start. You can
also check yourself under Content, or turn the check off in the settings.
If you installed it with RecompStore, the store updates it instead.

To update from 1.0.0 beta 1, or by hand: close the game and copy the new
PPSA43817 folder over the old one.

Your game, add-ons, settings and save are kept in /data/asura/.


PLAY

- The start screen has the settings, add-ons, save backup and credits.
- In the game, L1 + R1 + touch pad opens the settings.
- 4K at 60 fps is the default. For 120 fps you need a 120 Hz TV. Choose
  it in the settings, then close and open the game.


IF SOMETHING GOES WRONG

- The game closes at once: your homebrew setup has to give games access
  to /data.
- The install helper does not start: check that the ELF loader is running
  on port 9021 and supports your firmware.
- The picture is not 4K at 120 fps: many TVs take 4K only at 60 Hz.
  Choose 60 fps for 4K.
- Something moves oddly: the original was made for 30 fps. Try 30 fps.

When you report a problem, add your console model, firmware, settings and
the file /data/asura/asura.log.


REMOVE

Delete /data/homebrew/PPSA43817. Your game, settings and save are in
/data/asura/. Back up your save before you delete that folder.


TESTED

PS5 on firmware 14.42. 12.00 to 14.40 and the PS5 Pro should work but are
not tested yet. Below 12.00 is not known. A firmware newer than 14.42
needs an updated install helper.


THANKS AND LICENCE

PauloUbirajara for Asura's Wrath Recompiled and its renderer, mihawk-99
for the PS5 Vulkan driver, holdmysocks for the first ReXGlue port to PS5,
the ReXGlue, Xenia and hedge-dev teams, and the PS5 homebrew scene. The
full credits are in the game's start screen.

Free software under GPL-3.0. The licences of everything inside are in the
licenses folder, and the source code is on the project's GitHub page.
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
