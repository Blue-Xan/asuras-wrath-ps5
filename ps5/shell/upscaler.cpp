// SPDX-License-Identifier: GPL-3.0-only
#include "upscaler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <thread>

#include <immintrin.h>

namespace recomp::shell {
namespace {

constexpr int kFeatures = 64;
constexpr int kHiddenLayers = 16;
constexpr int kShuffle = 4;
constexpr int kColors = 3;
constexpr int kTaps = 9;
constexpr int kBlock = 16;
constexpr int kTileWidth = 320;
constexpr int kTileHeight = 240;
constexpr int kMargin = kHiddenLayers + 2 + 2;
constexpr uint32_t kHalfFloatTag = 0x01306B47;

class WeightReader {
 public:
  explicit WeightReader(std::vector<char> data) : data_(std::move(data)) {}

  bool HalfFloats(size_t count, std::vector<float>& out) {
    uint32_t tag = 0;
    const size_t bytes = (count * sizeof(uint16_t) + 3) & ~size_t(3);
    if (data_.size() - at_ < sizeof tag + bytes)
      return false;
    std::memcpy(&tag, &data_[at_], sizeof tag);
    if (tag != kHalfFloatTag)
      return false;
    at_ += sizeof tag;
    out.resize(count);
    for (size_t i = 0; i < count; ++i) {
      uint16_t half;
      std::memcpy(&half, &data_[at_ + i * sizeof half], sizeof half);
      out[i] = _cvtsh_ss(half);
    }
    at_ += bytes;
    return true;
  }

  bool Floats(size_t count, std::vector<float>& out) {
    const size_t bytes = count * sizeof(float);
    if (data_.size() - at_ < bytes)
      return false;
    out.resize(count);
    std::memcpy(out.data(), &data_[at_], bytes);
    at_ += bytes;
    return true;
  }

  bool finished() const { return at_ == data_.size(); }

 private:
  std::vector<char> data_;
  size_t at_ = 0;
};

std::vector<float> Interleave(const std::vector<float>& weights, int inputs, int outputs) {
  std::vector<float> packed(weights.size());
  for (int o = 0; o < outputs; ++o) {
    for (int i = 0; i < inputs; ++i) {
      for (int t = 0; t < kTaps; ++t) {
        const size_t to =
            (size_t(o / kBlock) * kTaps * inputs + size_t(t) * inputs + i) * kBlock + o % kBlock;
        packed[to] = weights[(size_t(o) * inputs + i) * kTaps + t];
      }
    }
  }
  return packed;
}

struct Kernel {
  const float* weights;
  const float* bias;
  const float* slope;
  int inputs;
  int outputs;
  size_t row;
};

template <int kPixels>
void Convolve(const Kernel& kernel, const float* in, float* out) {
  __m256 low[kPixels], high[kPixels];
  for (int p = 0; p < kPixels; ++p) {
    low[p] = _mm256_loadu_ps(kernel.bias);
    high[p] = _mm256_loadu_ps(kernel.bias + 8);
  }
  const float* weights = kernel.weights;
  for (int y = 0; y < 3; ++y) {
    const float* taps = in + y * kernel.row;
    for (int i = 0; i < 3 * kernel.inputs; ++i, weights += kBlock) {
      const __m256 w0 = _mm256_loadu_ps(weights), w1 = _mm256_loadu_ps(weights + 8);
      for (int p = 0; p < kPixels; ++p) {
        const __m256 value = _mm256_broadcast_ss(taps + i + p * kernel.inputs);
        low[p] = _mm256_fmadd_ps(value, w0, low[p]);
        high[p] = _mm256_fmadd_ps(value, w1, high[p]);
      }
    }
  }
  const auto activate = [](__m256 v, const float* slope) {
    const __m256 zero = _mm256_setzero_ps();
    return _mm256_fmadd_ps(_mm256_min_ps(v, zero), _mm256_loadu_ps(slope), _mm256_max_ps(v, zero));
  };
  for (int p = 0; p < kPixels; ++p, out += kernel.outputs) {
    _mm256_storeu_ps(out, activate(low[p], kernel.slope));
    _mm256_storeu_ps(out + 8, activate(high[p], kernel.slope + 8));
  }
}

struct Phase {
  int first;
  std::array<float, 4> weights;
};
std::array<Phase, Upscaler::kScale> ShrinkPhases() {
  const auto cubic = [](float d) {
    constexpr float a = -0.75f;
    d = std::fabs(d);
    if (d <= 1)
      return ((a + 2) * d - (a + 3)) * d * d + 1;
    return d < 2 ? (((d - 5) * d + 8) * d - 4) * a : 0.0f;
  };
  std::array<Phase, Upscaler::kScale> phases{};
  for (int i = 0; i < Upscaler::kScale; ++i) {
    const float at = (float(i) + 0.5f) * kShuffle / Upscaler::kScale - 0.5f;
    phases[i].first = int(std::floor(at)) - 1;
    for (int k = 0; k < 4; ++k)
      phases[i].weights[k] = cubic(at - float(phases[i].first + k));
  }
  return phases;
}

}  // namespace

struct Upscaler::FeatureMap {
  FeatureMap(int w, int h, int c)
      : width(w), height(h), channels(c), row(size_t(w + 2) * c), data(row * (h + 2)) {}
  float* At(int x, int y) { return &data[size_t(y + 1) * row + size_t(x + 1) * channels]; }
  const float* At(int x, int y) const {
    return &data[size_t(y + 1) * row + size_t(x + 1) * channels];
  }

  int width, height, channels;
  size_t row;
  std::vector<float> data;
};

bool Upscaler::Load(const std::filesystem::path& weights) {
  std::ifstream in(weights, std::ios::binary);
  WeightReader reader({std::istreambuf_iterator<char>(in), {}});
  std::vector<Convolution> layers;
  for (int i = 0; i < kHiddenLayers + 2; ++i) {
    const bool last = i == kHiddenLayers + 1;
    Convolution layer;
    layer.inputs = i ? kFeatures : kColors;
    layer.outputs = last ? kColors * kShuffle * kShuffle : kFeatures;
    std::vector<float> plain;
    if (!reader.HalfFloats(size_t(layer.inputs) * layer.outputs * kTaps, plain) ||
        !reader.Floats(size_t(layer.outputs), layer.bias)) {
      return false;
    }
    layer.weights = Interleave(plain, layer.inputs, layer.outputs);
    if (last) {
      layer.slope.assign(size_t(layer.outputs), 1.0f);
    } else if (!reader.Floats(size_t(layer.outputs), layer.slope)) {
      return false;
    }
    layers.push_back(std::move(layer));
  }
  if (!reader.finished())
    return false;
  layers_ = std::move(layers);
  return true;
}

void Upscaler::Run(const Convolution& layer, const FeatureMap& in, FeatureMap& out) {
  constexpr int kStep = 6;
  for (int y = 0; y < in.height; ++y) {
    for (int block = 0; block < layer.outputs / kBlock; ++block) {
      const size_t offset = size_t(block) * kBlock;
      const Kernel kernel{&layer.weights[offset * layer.inputs * kTaps],
                          &layer.bias[offset],
                          &layer.slope[offset],
                          layer.inputs,
                          layer.outputs,
                          in.row};
      int x = 0;
      for (; x + kStep <= in.width; x += kStep)
        Convolve<kStep>(kernel, in.At(x - 1, y - 1), out.At(x, y) + offset);
      for (; x < in.width; ++x)
        Convolve<1>(kernel, in.At(x - 1, y - 1), out.At(x, y) + offset);
    }
  }
}

void Upscaler::EnlargeTile(const Pixels& source, int left, int top, int width, int height,
                           const std::atomic<bool>& stop, Pixels& result) const {
  const int wide = width + 2 * kMargin, high = height + 2 * kMargin;
  FeatureMap colors(wide, high, kColors);
  for (int y = 0; y < high; ++y) {
    const int from_y = std::clamp(top + y - kMargin, 0, source.height - 1);
    for (int x = 0; x < wide; ++x) {
      const int from_x = std::clamp(left + x - kMargin, 0, source.width - 1);
      const uint8_t* pixel = &source.rgba[(size_t(from_y) * source.width + from_x) * 4];
      for (int c = 0; c < kColors; ++c)
        colors.At(x, y)[c] = float(pixel[c]) / 255.0f;
    }
  }

  FeatureMap current(wide, high, kFeatures), next(wide, high, kFeatures);
  FeatureMap detail(wide, high, layers_.back().outputs);
  Run(layers_.front(), colors, current);
  for (int i = 1; i <= kHiddenLayers; ++i) {
    if (stop)
      return;
    Run(layers_[i], current, next);
    std::swap(current.data, next.data);
  }
  Run(layers_.back(), current, detail);

  const auto sample = [&](int x, int y, int c) {
    const int px = kMargin + (x >> 2), py = kMargin + (y >> 2);
    return detail.At(px, py)[c * kShuffle * kShuffle + (y & 3) * kShuffle + (x & 3)] +
           colors.At(px, py)[c];
  };
  static const auto phases = ShrinkPhases();
  const int out_width = width * kScale;
  constexpr int kContext = 2;
  const int rows = height * kShuffle + 2 * kContext;
  std::vector<float> narrowed(size_t(rows) * out_width * kColors);
  for (int y = 0; y < rows; ++y) {
    float* to = &narrowed[size_t(y) * out_width * kColors];
    for (int x = 0; x < out_width; ++x) {
      const Phase& phase = phases[x % kScale];
      const int first = x / kScale * kShuffle + phase.first;
      for (int c = 0; c < kColors; ++c) {
        float sum = 0;
        for (int k = 0; k < 4; ++k)
          sum += phase.weights[k] * sample(first + k, y - kContext, c);
        *to++ = sum;
      }
    }
  }
  for (int y = 0; y < height * kScale; ++y) {
    const Phase& phase = phases[y % kScale];
    const int first = y / kScale * kShuffle + phase.first + kContext;
    uint8_t* to = &result.rgba[(size_t(top * kScale + y) * result.width + left * kScale) * 4];
    for (int x = 0; x < out_width; ++x, to += 4) {
      for (int c = 0; c < kColors; ++c) {
        float sum = 0;
        for (int k = 0; k < 4; ++k) {
          sum += phase.weights[k] * narrowed[(size_t(first + k) * out_width + x) * kColors + c];
        }
        to[c] = uint8_t(std::clamp(sum, 0.0f, 1.0f) * 255.0f + 0.5f);
      }
      to[3] = 255;
    }
  }
}

Pixels Upscaler::Enlarge(const Pixels& source, int threads, const std::atomic<bool>& stop) const {
  if (layers_.empty() || source.empty())
    return {};
  Pixels result{source.width * kScale, source.height * kScale, {}};
  result.rgba.resize(size_t(result.width) * result.height * 4);
  const int across = (source.width + kTileWidth - 1) / kTileWidth;
  const int down = (source.height + kTileHeight - 1) / kTileHeight;
  std::atomic<int> next_tile{0};
  const auto work = [&] {
    for (int tile; !stop && (tile = next_tile++) < across * down;) {
      const int left = tile % across * kTileWidth, top = tile / across * kTileHeight;
      EnlargeTile(source, left, top, std::min(kTileWidth, source.width - left),
                  std::min(kTileHeight, source.height - top), stop, result);
    }
  };
  std::vector<std::thread> workers;
  for (int i = 1; i < threads; ++i)
    workers.emplace_back(work);
  work();
  for (std::thread& worker : workers)
    worker.join();
  if (stop)
    return {};
  return result;
}

}  // namespace recomp::shell
