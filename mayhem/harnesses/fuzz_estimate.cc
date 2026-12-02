// Whole KISS-Matcher pipeline through the public API: KISSMatcher::estimate(src, tgt)
// (voxel-grid sampling -> FasterPFH features -> ROBIN/flann matching + pruning -> GNC/Quatro solver).
//
// Input: byte0 flags (bit0 voxel sampling, bit1 Quatro, bit2 linearity filter, bit7 raw float32
// points instead of int16 fixed-point), byte1 voxel size (0.05..1.0 m), bytes2-3 src/tgt split
// ratio, rest: the two point clouds back to back (see cloud_decode.h).
#include <cstdint>
#include <exception>

#include <kiss_matcher/KISSMatcher.hpp>

#include "cloud_decode.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 4) return -1;
  const uint8_t flags      = data[0];
  const float voxel_size   = 0.05f + (static_cast<float>(data[1]) / 255.0f) * 0.95f;
  const uint16_t ratio     = static_cast<uint16_t>(data[2] | (data[3] << 8));
  const bool raw_float     = flags & 0x80;
  const float thr_linearity = (flags & 4) ? 0.9f : 1.0f;
  data += 4;
  size -= 4;
  const size_t cut = km_fuzz::SplitAt(size, ratio, km_fuzz::PointStride(raw_float));
  const auto src   = km_fuzz::DecodeCloud(data, cut, raw_float);
  const auto tgt   = km_fuzz::DecodeCloud(data + cut, size - cut, raw_float);
  try {
    // The config constructor throws std::runtime_error on invalid parameters (its documented contract).
    kiss_matcher::KISSMatcherConfig config(voxel_size, flags & 1, flags & 2, thr_linearity);
    kiss_matcher::KISSMatcher matcher(config);
    matcher.estimate(src, tgt);
  } catch (const std::exception &) {
  }
  return 0;
}
