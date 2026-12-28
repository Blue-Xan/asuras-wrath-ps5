// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "pixels.h"

#include <atomic>
#include <filesystem>
#include <vector>

namespace recomp::shell {

// Runs the realesr-animevideov3-x3 network of xinntao/Real-ESRGAN (BSD-3-Clause)
class Upscaler {
 public:
  static constexpr int kScale = 3;

  bool Load(const std::filesystem::path& weights);
  bool loaded() const { return !layers_.empty(); }

  Pixels Enlarge(const Pixels& source, int threads, const std::atomic<bool>& stop) const;

 private:
  struct Convolution {
    int inputs = 0;
    int outputs = 0;
    std::vector<float> weights;
    std::vector<float> bias;
    std::vector<float> slope;
  };
  struct FeatureMap;

  static void Run(const Convolution& layer, const FeatureMap& in, FeatureMap& out);
  void EnlargeTile(const Pixels& source, int left, int top, int width, int height,
                   const std::atomic<bool>& stop, Pixels& result) const;

  std::vector<Convolution> layers_;
};

}  // namespace recomp::shell
