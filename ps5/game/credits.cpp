// SPDX-License-Identifier: GPL-3.0-only
#include "credits.h"

namespace asura {

std::vector<recomp::shell::Credit> Credits() {
  return {
      {"This version", ""},
      {"BlueXan", "PlayStation 5 port, start screen and installer"},
      {"Claude by Anthropic", "Helped write and test the port"},
      {"Astra by OpenAI", "Helped write this version"},

      {"The game", ""},
      {"CyberConnect2", "Made Asura's Wrath"},
      {"Capcom", "Published it. The game, its art and its music are theirs."},

      {"The GOATs: without them, nothing", ""},
      {"PauloUbirajara",
       "Asura's Wrath Recompiled, the PC version this is built on, and mantra, its Vulkan "
       "renderer. Thank you to everyone who contributed to it."},
      {"mihawk-99",
       "Brought Mesa's RADV driver to PlayStation 5. Every frame you see goes through it."},
      {"holdmysocks",
       "The first ReXGlue game on PlayStation 5. This port follows the path it cleared, and uses "
       "its sound, controller and build code."},

      {"ReXGlue: the recompiler and runtime", ""},
      {"Tom (crack)", "Founder"},
      {"Loreaxe", "Linux"},
      {"mystixor", "Windows"},
      {"mrcmunir", "Linux and ARM64"},
      {"sanjay900", "Linux and SDL"},
      {"Roxxsen", "Automated builds"},
      {"Graine25, Toby", "Project support"},
      {"And its community", "Everyone who sent code, reported a problem or tested a build"},

      {"The Xbox 360 pioneers", ""},
      {"Xenia",
       "Ben Vanik and contributors. Years of research into the Xbox 360 that all of this stands "
       "on."},
      {"hedge-dev",
       "XenonRecomp, which showed the way for recompiling Xbox 360 games, and XenosRecomp, which "
       "translates this game's shaders"},
      {"rexdex", "The original Xbox 360 recompiler"},

      {"The PlayStation 5 scene", ""},
      {"John T\xC3\xB6rnblom",
       "The PS5 payload SDK and its ELF loader, with the ps5-payload-dev contributors"},
      {"EchoStretch, sleirsgoevy", "kstuff"},
      {"drakmor", "ShadowMountPlus"},
      {"phantomptr", "PS5Upload"},
      {"BlackBearReloaded", "ps5-opengl and the native app groundwork"},
      {"And everyone else",
       "The researchers and developers who opened this console up and shared how"},

      {"Built with", ""},
      {"Mesa and LLVM", "The graphics driver and the compiler underneath"},
      {"FFmpeg", "Movies and sound decoding"},
      {"SDL, Dear ImGui", "The window and the drawing of this screen"},
      {"AMD FSR 1", "Upscaling. Also Snapdragon GSR 1 by Qualcomm and NVIDIA Image Scaling."},
      {"libmspack", "Unpacking the game's files"},
      {"Mbed TLS, zlib", "Safe downloads and unpacking for updates"},
      {"Real-ESRGAN",
       "The network that enlarges the paintings behind this screen, by Xintao Wang and "
       "contributors"},
      {"Inter", "The typeface of this text, by The Inter Project Authors"},

      {"4K textures", ""},
      {"Real-ESRGAN",
       "x4plus and x4plus-anime (BSD 3-Clause)\n"
       "https://github.com/xinntao/Real-ESRGAN"},
      {"4x-PBRify V4",
       "Kim2091 (CC0 1.0)\n"
       "https://openmodeldb.info/models/4x-PBRify-UpscalerV4"},
      {"SeedVR2",
       "ByteDance (Apache 2.0)\n"
       "https://github.com/ByteDance-Seed/SeedVR"},

      {"Licence", ""},
      {"GPL-3.0", "Free software. The source code comes with every release."},
      {"Please note",
       "Made by fans. Not connected with Capcom, CyberConnect2 or Sony. You need your own copy of "
       "the game."},
  };
}

}  // namespace asura
