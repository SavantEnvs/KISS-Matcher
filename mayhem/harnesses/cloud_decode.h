// Shared input decoding for the KISS-Matcher harnesses.
//
// Points are decoded from the fuzz bytes in one of two encodings, picked by the caller:
//   * fixed-point: three little-endian int16 per point, scaled by 1/100 (metres, +-327 m), the
//     scale of the LiDAR clouds the library is built for;
//   * raw float32: three IEEE floats per point. Non-finite points are dropped, exactly as the
//     upstream CLI (cpp/examples run_kiss_matcher) does before it calls the library.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include <Eigen/Core>

namespace km_fuzz {

inline size_t PointStride(bool raw_float) { return raw_float ? 12 : 6; }

inline std::vector<Eigen::Vector3f> DecodeCloud(const uint8_t *data, size_t size, bool raw_float) {
  std::vector<Eigen::Vector3f> out;
  const size_t stride = PointStride(raw_float);
  out.reserve(size / stride);
  for (size_t i = 0; i + stride <= size; i += stride) {
    float p[3];
    if (raw_float) {
      std::memcpy(p, data + i, sizeof(p));
      if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
    } else {
      for (int k = 0; k < 3; ++k) {
        int16_t v;
        std::memcpy(&v, data + i + 2 * k, sizeof(v));
        p[k] = static_cast<float>(v) / 100.0f;
      }
    }
    out.emplace_back(p[0], p[1], p[2]);
  }
  return out;
}

// Splits [data, data+size) at a point boundary chosen by a 16-bit ratio (0..65535 -> 0..1).
inline size_t SplitAt(size_t size, uint16_t ratio, size_t stride) {
  size_t cut = static_cast<size_t>((static_cast<double>(ratio) / 65535.0) * static_cast<double>(size));
  cut -= cut % stride;
  return cut > size ? size : cut;
}

}  // namespace km_fuzz
