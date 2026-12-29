// SPDX-License-Identifier: GPL-3.0-only
#include "canvas.h"
#include "common/file_io.h"
#include "easing.h"
#include "layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <rex/logging.h>

extern "C" unsigned char* stbi_load_from_memory(const unsigned char* buffer, int length, int* width,
                                                int* height, int* channels, int wanted_channels);
extern "C" void stbi_image_free(void* pixels);

namespace recomp::shell {
namespace {

constexpr float kPictureFadeSeconds = 0.22f;
constexpr ImWchar kGlyphRanges[] = {0x0020, 0x017F, 0x2018, 0x201D, 0x2022, 0x2026, 0};

ImTextureRef TextureRef(const rex::ui::ImmediateTexture* texture) {
  return ImTextureRef(
      reinterpret_cast<ImTextureID>(const_cast<rex::ui::ImmediateTexture*>(texture)));
}

ImU32 White(float alpha) {
  return IM_COL32(255, 255, 255, int(Clamp01(alpha) * 255));
}

// Sample a small copy once. A separable tent filter keeps brush detail behind the glass soft.
Pixels Frost(const Pixels& source, ImU32 tint) {
  constexpr int w = 160, h = 90;
  Pixels image{w, h, std::vector<uint8_t>(w * h * 4, 255)};
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      int sum[3]{};
      for (int j = 1; j < 8; j += 2) {
        const int sy = (8 * y + j) * source.height / (8 * h);
        for (int i = 1; i < 8; i += 2) {
          const int sx = (8 * x + i) * source.width / (8 * w);
          for (int c = 0; c < 3; ++c)
            sum[c] += source.rgba[(sy * source.width + sx) * 4 + c];
        }
      }
      for (int c = 0; c < 3; ++c)
        image.rgba[(y * w + x) * 4 + c] = uint8_t(sum[c] / 16);
    }
  }
  const int shifts[] = {IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT};
  for (bool vertical : {false, true}) {
    const auto input = image.rgba;
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        for (int c = 0; c < 3; ++c) {
          int sum = 0;
          for (int i = -2; i <= 2; ++i) {
            const int sx = vertical ? x : std::clamp(x + i, 0, w - 1);
            const int sy = vertical ? std::clamp(y + i, 0, h - 1) : y;
            sum += (3 - std::abs(i)) * input[(sy * w + sx) * 4 + c];
          }
          const int base = int(tint >> shifts[c]) & 255;
          image.rgba[(y * w + x) * 4 + c] =
              uint8_t(vertical ? (base * 3 + sum / 9) / 4 : sum / 9);
        }
      }
    }
  }
  return image;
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
    const auto data = ReadWholeFile(theme_.folder / file);
    Pixels pixels;
    int channels = 0;
    unsigned char* decoded = data.empty() ? nullptr :
        stbi_load_from_memory(data.data(), int(data.size()), &pixels.width, &pixels.height,
                              &channels, 4);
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
  if (name == "backdrop" || !theme_.pictures.contains(name)) {
    const Pixels blurred = Frost(pixels, theme_.glass);
    pictures_[name].glass = drawer_->CreateTexture(blurred.width, blurred.height,
                                                   rex::ui::ImmediateTextureFilter::kLinear,
                                                   false, blurred.rgba.data());
    // The gallery cache contains only the finished painting. Sample a 720p view of it.
    if (pixels.width == 3840 && pixels.height == 2160 && !theme_.pictures.contains(name)) {
      std::vector<uint8_t> small(1280 * 720 * 4);
      for (int y = 0; y < 720; ++y) {
        for (int x = 0; x < 1280; ++x) {
          const auto offset = ((y * 3 + 1) * pixels.width + x * 3 + 1) * 4;
          std::copy_n(&pixels.rgba[offset], 4, &small[(y * 1280 + x) * 4]);
        }
      }
      pictures_[name].small = drawer_->CreateTexture(1280, 720,
          rex::ui::ImmediateTextureFilter::kLinear, false, small.data());
    }
  }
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
  list_->AddImage(TextureRef(picture->texture.get()), position,
                  ImVec2(position.x + size.x, position.y + size.y), ImVec2(0, 0), ImVec2(1, 1),
                  color);
}

void Canvas::FullScreenImage(const std::string& name, float alpha) const {
  const Picture* picture = Find(name);
  if (picture && alpha > 0)
    Image(name, ImVec2(0, 0), ImGui::GetIO().DisplaySize,
          alpha * SmoothStep(picture->seconds_shown / kPictureFadeSeconds));
}

void Canvas::GlassImage(const std::string& name, float width, float alpha) const {
  using namespace layout;
  const Picture* picture = Find(name);
  if (!picture || alpha <= 0)
    return;
  if (!picture->glass) {
    Pane(width, 0.94f);
    return;
  }
  const float top = width + theme_.cut / 2, bottom = width - theme_.cut / 2;
  const ImU32 color = White(alpha * SmoothStep(picture->seconds_shown / kPictureFadeSeconds));
  // A dark margin can reflect the brighter part of the same painting.
  const auto u_at = [&](float x) {
    return name == theme_.reflection ? 0.84f - 0.41f * x / width : x / kScreenWidth;
  };
  list_->AddImageQuad(TextureRef(picture->glass.get()), ImVec2(0, 0), ImVec2(top, 0),
                      ImVec2(bottom, kScreenHeight), ImVec2(0, kScreenHeight),
                      ImVec2(u_at(0), 0), ImVec2(u_at(top), 0),
                      ImVec2(u_at(bottom), 1), ImVec2(u_at(0), 1), color);
  // Refract a narrow strip at the cut.
  constexpr float inset = 3, shift = 2;
  const float u = (top + shift) / kScreenWidth, v = (bottom + shift) / kScreenWidth;
  list_->AddImageQuad(TextureRef(picture->texture.get()), ImVec2(top - inset, 0), ImVec2(top, 0),
                      ImVec2(bottom, kScreenHeight), ImVec2(bottom - inset, kScreenHeight),
                      ImVec2(u - inset / kScreenWidth, 0), ImVec2(u, 0), ImVec2(v, 1),
                      ImVec2(v - inset / kScreenWidth, 1), WithAlpha(color, 0.62f));
}

void Canvas::Pane(float width, float tint, float light) const {
  const ImVec2 top(width + theme_.cut / 2, 0), bottom(width - theme_.cut / 2, layout::kScreenHeight);
  if (tint > 0)
    list_->AddQuadFilled(ImVec2(0, 0), top, bottom, ImVec2(0, bottom.y),
                         WithAlpha(theme_.glass, tint));
  list_->AddLine(top, bottom, WithAlpha(theme_.rim, 0.58f + light * 0.32f), 1.1f);
}

void Canvas::DrawComparison(const std::string& name) const {
  using namespace layout;
  const Picture* picture = Find(name);
  if (!picture || !picture->small)
    return;
  // Keep both halves registered with the full-screen painting behind the gauge.
  constexpr float left = 0, centre = (kScreenWidth + kPaneWidth) / 2;
  const float top = centre + theme_.cut / 2, bottom = centre - theme_.cut / 2;
  const ImVec2 a(top, 0), b(bottom, kScreenHeight);
  list_->AddImageQuad(TextureRef(picture->small.get()), ImVec2(0, 0), a, b,
                      ImVec2(0, kScreenHeight), ImVec2(0, 0), ImVec2(top / kScreenWidth, 0),
                      ImVec2(bottom / kScreenWidth, 1), ImVec2(0, 1));
  list_->AddLine(a, b, theme_.rim, 1.4f);
  const ImU32 shade = WithAlpha(theme_.shade, 0.85f), clear = WithAlpha(theme_.shade, 0);
  list_->AddRectFilled(ImVec2(left, 0), ImVec2(kScreenWidth, 66), shade);
  list_->AddRectFilledMultiColor(ImVec2(left, 66), ImVec2(kScreenWidth, 120),
                                shade, shade, clear, clear);
  const float label = Measure(fonts_.bold, 22, theme_.original).x;
  Text(fonts_.bold, 22, ImVec2(top - label - 31, 31), theme_.ink, theme_.original);
  Text(fonts_.bold, 22, ImVec2(top + 19, 31), theme_.ink, theme_.result);
}

void Canvas::RevealedImage(const std::string& name, ImVec2 position, ImVec2 size, float fraction,
                           float alpha) const {
  constexpr int kBands = 11;
  constexpr float kFeather = 26;
  const Picture* picture = Find(name);
  if (!picture || fraction <= 0)
    return;
  if (fraction >= 1)
    return Image(name, position, size, alpha);
  const float edge = size.x * Clamp01(fraction), band = size.y / kBands;
  list_->PushTexture(TextureRef(picture->texture.get()));
  for (int i = 0; i < kBands; ++i) {
    const float flicker = 7 * std::sin(i * 2.4f) + 5 * std::sin(i * 5.1f);
    const float end = std::clamp(edge + flicker + 6, 0.0f, size.x);
    const float solid = std::max(0.0f, end - kFeather);
    const std::array<std::pair<float, ImU32>, 3> columns = {
        {{0, White(alpha)}, {solid, White(alpha)}, {end, White(0)}}};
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
  list_->AddText(font, size, position, color, text.c_str(), nullptr, wrap);
}

float Canvas::ButtonIcon(Button button, float x, float center_y) const {
  if (button == Button::kL1 || button == Button::kR1) {
    constexpr float kWidth = 34, kHalfHeight = 13, kLabelSize = 19;
    const std::string label = button == Button::kL1 ? "L1" : "R1";
    list_->AddRect(ImVec2(x, center_y - kHalfHeight), ImVec2(x + kWidth, center_y + kHalfHeight),
                   theme_.ink, 6, 0, 1.6f);
    const float inset = (kWidth - Measure(fonts_.bold, kLabelSize, label).x) / 2;
    Text(fonts_.bold, kLabelSize, ImVec2(x + inset, center_y - 12), theme_.ink, label);
    return kWidth;
  }

  constexpr float kRadius = 13, kStroke = 2.2f;
  const ImVec2 center(x + kRadius, center_y);
  const auto at = [&](float dx, float dy) { return ImVec2(center.x + dx, center.y + dy); };
  list_->AddCircleFilled(center, kRadius, WithAlpha(theme_.shade, 0.75f), 32);
  switch (button) {
    case Button::kCross:
      list_->AddLine(at(-5.8f, -5.8f), at(5.8f, 5.8f), IM_COL32(142, 178, 255, 255), kStroke);
      list_->AddLine(at(5.8f, -5.8f), at(-5.8f, 5.8f), IM_COL32(142, 178, 255, 255), kStroke);
      break;
    case Button::kCircle:
      list_->AddCircle(center, 7.0f, IM_COL32(255, 116, 108, 255), 28, kStroke);
      break;
    default:
      list_->AddRect(at(-6.1f, -6.1f), at(6.1f, 6.1f), IM_COL32(244, 150, 214, 255), 0, 0, kStroke);
      break;
  }
  return 2 * kRadius;
}

}  // namespace recomp::shell
