// SPDX-License-Identifier: GPL-3.0-only
#include "canvas.h"
#include "easing.h"
#include "layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <vector>

#include <rex/logging.h>

extern "C" unsigned char* stbi_load_from_memory(const unsigned char* buffer, int length, int* width,
                                                int* height, int* channels, int wanted_channels);
extern "C" void stbi_image_free(void* pixels);

namespace recomp::shell {
namespace {

constexpr float kPictureFadeSeconds = 0.8f;
constexpr ImWchar kGlyphRanges[] = {0x0020, 0x017F, 0x2018, 0x201D, 0x2022, 0x2026, 0};

ImTextureRef TextureRef(const rex::ui::ImmediateTexture* texture) {
  return ImTextureRef(
      reinterpret_cast<ImTextureID>(const_cast<rex::ui::ImmediateTexture*>(texture)));
}

ImU32 White(float alpha) {
  return IM_COL32(255, 255, 255, int(Clamp01(alpha) * 255));
}

}  // namespace

Fonts AddFonts(ImFontAtlas* atlas, const Theme& theme, float pixels_per_unit) {
  constexpr float kTextSize = 20, kBoldSize = 26;
  atlas->TexMinWidth = 4096;
  const auto add = [&](const std::string& file, float size) -> ImFont* {
    const auto path = theme.folder / file;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
      REXLOG_WARN("theme font missing: {}", path.string());
      return nullptr;
    }
    ImFontConfig config;
    config.OversampleH = 1;
    config.OversampleV = 1;
    return atlas->AddFontFromFileTTF(path.string().c_str(), size * pixels_per_unit, &config,
                                     kGlyphRanges);
  };
  Fonts fonts;
  fonts.text = add(theme.text_font, kTextSize);
  fonts.bold = add(theme.bold_font, kBoldSize);
  if (!fonts.text)
    fonts.text = fonts.bold ? fonts.bold : atlas->AddFontDefault();
  if (!fonts.bold)
    fonts.bold = fonts.text;
  return fonts;
}

Canvas::Canvas(Theme theme, Fonts fonts, rex::ui::ImmediateDrawer* drawer)
    : theme_(std::move(theme)), fonts_(fonts), drawer_(drawer) {
  LoadThemePictures();
}

void Canvas::LoadThemePictures() {
  for (const auto& [name, file] : theme_.pictures) {
    std::ifstream in(theme_.folder / file, std::ios::binary);
    const std::vector<char> data((std::istreambuf_iterator<char>(in)), {});
    Pixels pixels;
    int channels = 0;
    unsigned char* decoded =
        data.empty()
            ? nullptr
            : stbi_load_from_memory(reinterpret_cast<const unsigned char*>(data.data()),
                                    int(data.size()), &pixels.width, &pixels.height, &channels, 4);
    if (!decoded) {
      REXLOG_WARN("theme picture missing or unreadable: {}", file);
      continue;
    }
    pixels.rgba.assign(decoded, decoded + size_t(pixels.width) * pixels.height * 4);
    stbi_image_free(decoded);
    AddPicture(name, pixels);
    pictures_[name].seconds_shown = kPictureFadeSeconds;
  }
}

void Canvas::AddPicture(const std::string& name, const Pixels& pixels) {
  if (pixels.empty())
    return;
  pictures_[name] = {drawer_->CreateTexture(uint32_t(pixels.width), uint32_t(pixels.height),
                                            rex::ui::ImmediateTextureFilter::kLinear, false,
                                            pixels.rgba.data())};
}

void Canvas::BeginFrame(ImDrawList* list, float dt) {
  list_ = list;
  for (auto& [name, picture] : pictures_)
    picture.seconds_shown += dt;
}

const Canvas::Picture* Canvas::Find(const std::string& name) const {
  const auto found = pictures_.find(name);
  return found == pictures_.end() || !found->second.texture ? nullptr : &found->second;
}

float Canvas::PictureAspect(const std::string& name) const {
  const Picture* picture = Find(name);
  return picture ? float(picture->texture->width) / float(picture->texture->height) : 0;
}

void Canvas::Image(const std::string& name, ImVec2 position, ImVec2 size, float alpha) const {
  if (const Picture* picture = Find(name)) {
    list_->AddImage(TextureRef(picture->texture.get()), position,
                    ImVec2(position.x + size.x, position.y + size.y), ImVec2(0, 0), ImVec2(1, 1),
                    White(alpha));
  }
}

void Canvas::TintedImage(const std::string& name, ImVec2 position, ImVec2 size, ImU32 color) const {
  const Picture* picture = Find(name);
  if (!picture)
    return;
  const auto draw = [&](float offset, ImU32 tint) {
    const ImVec2 start(position.x + offset, position.y + offset);
    list_->AddImage(TextureRef(picture->texture.get()), start,
                    ImVec2(start.x + size.x, start.y + size.y), ImVec2(0, 0), ImVec2(1, 1), tint);
  };
  draw(1.2f, WithAlpha(theme_.shade, 0.6f));
  draw(0, color);
}

void Canvas::FullScreenImage(const std::string& name, float zoom, float alpha) const {
  const Picture* picture = Find(name);
  if (!picture || alpha <= 0)
    return;
  const float crop = (1 - 1 / zoom) / 2;
  list_->AddImage(TextureRef(picture->texture.get()), ImVec2(0, 0), ImGui::GetIO().DisplaySize,
                  ImVec2(crop, crop), ImVec2(1 - crop, 1 - crop),
                  White(alpha * SmoothStep(picture->seconds_shown / kPictureFadeSeconds)));
}

void Canvas::RevealedImage(const std::string& name, ImVec2 position, ImVec2 size, float fraction,
                           float time) const {
  constexpr int kBands = 11;
  constexpr float kFeather = 26;
  const Picture* picture = Find(name);
  if (!picture || fraction <= 0)
    return;
  const bool complete = fraction >= 1;
  const float edge = size.x * Clamp01(fraction), band = size.y / kBands;
  list_->PushTexture(TextureRef(picture->texture.get()));
  for (int i = 0; i < kBands; ++i) {
    const float flicker = 7 * std::sin(i * 2.4f + time * 5) + 5 * std::sin(i * 5.1f - time * 8.3f);
    const float end = std::clamp(edge + flicker + 6, 0.0f, size.x);
    const float solid = std::max(0.0f, end - kFeather);
    const std::array<std::pair<float, ImU32>, 3> columns = {
        {{0, White(1)}, {solid, White(1)}, {end, White(complete ? 1 : 0)}}};
    const float top = band * float(i), bottom = top + band;
    list_->PrimReserve(12, 6);
    const unsigned int first = list_->_VtxCurrentIdx;
    for (const auto& [x, color] : columns) {
      for (const float y : {top, bottom}) {
        list_->PrimWriteVtx(ImVec2(position.x + x, position.y + y), ImVec2(x / size.x, y / size.y),
                            color);
      }
    }
    for (const unsigned int quad : {first, first + 2}) {
      for (const unsigned int corner : {0u, 2u, 3u, 0u, 3u, 1u}) {
        list_->PrimWriteIdx(ImDrawIdx(quad + corner));
      }
    }
  }
  list_->PopTexture();
}

ImVec2 Canvas::Measure(ImFont* font, float size, const std::string& text, float wrap) {
  return font->CalcTextSizeA(size, FLT_MAX, wrap, text.c_str());
}

void Canvas::Text(ImFont* font, float size, ImVec2 position, ImU32 color, const std::string& text,
                  float wrap) const {
  const float alpha = float((color >> IM_COL32_A_SHIFT) & 0xFF) / 255;
  list_->AddText(font, size, ImVec2(position.x + 0.7f, position.y + 1.1f),
                 WithAlpha(theme_.shade, 0.55f * alpha), text.c_str(), nullptr, wrap);
  list_->AddText(font, size, position, color, text.c_str(), nullptr, wrap);
}

float Canvas::ButtonIcon(Button button, float x, float center_y) const {
  if (button == Button::kL1 || button == Button::kR1) {
    constexpr float kWidth = 34, kHalfHeight = 11, kLabelSize = 13;
    const std::string label = button == Button::kL1 ? "L1" : "R1";
    list_->AddRect(ImVec2(x, center_y - kHalfHeight), ImVec2(x + kWidth, center_y + kHalfHeight),
                   theme_.ink, 6, 0, 1.6f);
    const float inset = (kWidth - Measure(fonts_.bold, kLabelSize, label).x) / 2;
    Text(fonts_.bold, kLabelSize, ImVec2(x + inset, center_y - 8), theme_.ink, label);
    return kWidth;
  }

  constexpr float kRadius = 11, kStroke = 2;
  const ImVec2 center(x + kRadius, center_y);
  const auto at = [&](float dx, float dy) { return ImVec2(center.x + dx, center.y + dy); };
  list_->AddCircleFilled(center, kRadius, WithAlpha(theme_.shade, 0.75f), 32);
  switch (button) {
    case Button::kCross:
      list_->AddLine(at(-4.4f, -4.4f), at(4.4f, 4.4f), IM_COL32(142, 178, 255, 255), kStroke);
      list_->AddLine(at(4.4f, -4.4f), at(-4.4f, 4.4f), IM_COL32(142, 178, 255, 255), kStroke);
      break;
    case Button::kCircle:
      list_->AddCircle(center, 5.4f, IM_COL32(255, 116, 108, 255), 28, kStroke);
      break;
    default:
      list_->AddRect(at(-4.8f, -4.8f), at(4.8f, 4.8f), IM_COL32(244, 150, 214, 255), 0, 0, kStroke);
      break;
  }
  return 2 * kRadius;
}

}  // namespace recomp::shell
