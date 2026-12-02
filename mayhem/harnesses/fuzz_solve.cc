// KISSMatcher::solve(src_matched, tgt_matched): the GNC-TLS / Quatro robust registration solver
// (scale/rotation/translation estimation, TIM computation, TLS inlier selection) on 3xN double
// correspondence matrices.
//
// Input: byte0 flags (bit1 Quatro, bit7 raw float32 points), byte1 voxel size (0.05..1.0 m, sets
// the solver noise bound); rest: N src points then N tgt points (the input is halved).
#include <cstdint>
#include <exception>

#include <kiss_matcher/KISSMatcher.hpp>

#include "cloud_decode.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  const uint8_t flags    = data[0];
  const float voxel_size = 0.05f + (static_cast<float>(data[1]) / 255.0f) * 0.95f;
  const bool raw_float   = flags & 0x80;
  data += 2;
  size -= 2;
  const size_t stride = km_fuzz::PointStride(raw_float);
  const size_t half   = (size / stride / 2) * stride;
  const auto src      = km_fuzz::DecodeCloud(data, half, raw_float);
  const auto tgt      = km_fuzz::DecodeCloud(data + half, half, raw_float);
  const size_t n      = src.size() < tgt.size() ? src.size() : tgt.size();
  Eigen::Matrix<double, 3, Eigen::Dynamic> s(3, n), t(3, n);
  for (size_t i = 0; i < n; ++i) {
    s.col(i) = src[i].cast<double>();
    t.col(i) = tgt[i].cast<double>();
  }
  try {
    kiss_matcher::KISSMatcherConfig config(voxel_size, true, flags & 2);
    kiss_matcher::KISSMatcher matcher(config);
    matcher.solve(s, t);
  } catch (const std::exception &) {
  }
  return 0;
}
