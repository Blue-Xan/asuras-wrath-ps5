// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "pixels.h"
#include "theme.h"

#include <map>
#include <memory>
#include <string>

#include <rex/ui/immediate_drawer.h>

#include <imgui.h>

namespace recomp::shell {

struct Fonts {
  ImFont* text = nullptr;
  ImFont* bold = nullptr;
};

Fonts AddFonts(ImFontAtlas* atlas, const Theme& theme, float pixels_per_unit);

enum class Button { kCross, kCircle, kSquare, kL1, kR1 };

class Canvas {
 public:
  Canvas(Theme theme, Fonts fonts, rex::ui::ImmediateDrawer* drawer);

  void BeginFrame(ImDrawList* list, float dt);
  void AddPicture(const std::string& name, const Pixels& pixels);

  bool HasPicture(const std::string& name) const { return Find(name) != nullptr; }
  float PictureAspect(const std::string& name) const;
  void Image(const std::string& name, ImVec2 position, ImVec2 size, float alpha = 1) const;
  void TintedImage(const std::string& name, ImVec2 position, ImVec2 size, ImU32 color) const;
  void FullScreenImage(const std::string& name, float alpha) const;
  void GlassImage(const std::string& name, float width, float alpha) const;
  void Pane(float width, float tint, float light = 0) const;
  void DrawComparison(const std::string& name) const;
  void RevealedImage(const std::string& name, ImVec2 position, ImVec2 size, float fraction,
                     float alpha = 1) const;

  void Text(ImFont* font, float size, ImVec2 position, ImU32 color, const std::string& text,
            float wrap = 0) const;
  static ImVec2 Measure(ImFont* font, float size, const std::string& text, float wrap = 0);
  float ButtonIcon(Button button, float x, float center_y) const;

  ImDrawList* list() const { return list_; }
  const Theme& theme() const { return theme_; }
  ImFont* text_font() const { return fonts_.text; }
  ImFont* bold_font() const { return fonts_.bold; }

 private:
  struct Picture {
    std::unique_ptr<rex::ui::ImmediateTexture> texture;
    std::unique_ptr<rex::ui::ImmediateTexture> glass;
    std::unique_ptr<rex::ui::ImmediateTexture> small;
    float seconds_shown = 0;
  };

  const Picture* Find(const std::string& name) const;
  void LoadThemePictures();

  Theme theme_;
  Fonts fonts_;
  rex::ui::ImmediateDrawer* drawer_;
  ImDrawList* list_ = nullptr;
  std::map<std::string, Picture> pictures_;
};

}  // namespace recomp::shell
