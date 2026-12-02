// KISSMatcher::pruneAndSolve(src_matched, tgt_matched): ROBIN compatibility-graph outlier pruning
// (pmc max-clique / max-core) followed by the robust GNC/Quatro registration solver, on
// caller-supplied correspondences.
//
// Input: byte0 flags (bit1 Quatro, bit7 raw float32 points), byte1 voxel size (0.05..1.0 m),
// bytes2-3 split ratio; rest: two clouds, truncated to equal length (row i of each is a
// correspondence, which is the API's contract).
#include <algorithm>
#include <cstdint>
#include <exception>

#include <kiss_matcher/KISSMatcher.hpp>

#include "cloud_decode.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 4) return -1;
  const uint8_t flags    = data[0];
  const float voxel_size = 0.05f + (static_cast<float>(data[1]) / 255.0f) * 0.95f;
  const uint16_t ratio   = static_cast<uint16_t>(data[2] | (data[3] << 8));
  const bool raw_float   = flags & 0x80;
  data += 4;
  size -= 4;
  const size_t cut = km_fuzz::SplitAt(size, ratio, km_fuzz::PointStride(raw_float));
  auto src         = km_fuzz::DecodeCloud(data, cut, raw_float);
  auto tgt         = km_fuzz::DecodeCloud(data + cut, size - cut, raw_float);
  const size_t n   = std::min(src.size(), tgt.size());
  src.resize(n);
  tgt.resize(n);
  try {
    kiss_matcher::KISSMatcherConfig config(voxel_size, true, flags & 2);
    kiss_matcher::KISSMatcher matcher(config);
    matcher.pruneAndSolve(src, tgt);
  } catch (const std::exception &) {
  }
  return 0;
}
