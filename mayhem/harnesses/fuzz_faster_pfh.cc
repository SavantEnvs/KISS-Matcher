// FasterPFH (public header FasterPFH.hpp): setInputCloud + ComputeFeature, i.e. normal estimation
// with linearity filtering, SPFH/FPFH histograms, voxel hash maps and nanoflann radius search,
// with the radii fuzzed independently of the voxel size.
//
// Input: byte0 flags (bit0 voxel-grid sampling first, bit1 non-maxima suppression, bit7 raw float32
// points), byte1 normal radius (0.05..2.6 m), byte2 FPFH radius (0.05..5.1 m), byte3 linearity
// threshold (0..1); rest: one cloud.
#include <cstdint>
#include <exception>
#include <vector>

#include <kiss_matcher/FasterPFH.hpp>
#include <kiss_matcher/points/downsampling.hpp>

#include "cloud_decode.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 4) return -1;
  const uint8_t flags         = data[0];
  const float normal_radius   = 0.05f + static_cast<float>(data[1]) / 100.0f;
  const float fpfh_radius     = 0.05f + static_cast<float>(data[2]) / 50.0f;
  const float thr_linearity   = static_cast<float>(data[3]) / 255.0f;
  const bool raw_float        = flags & 0x80;
  auto cloud = km_fuzz::DecodeCloud(data + 4, size - 4, raw_float);
  try {
    if (flags & 1) cloud = kiss_matcher::VoxelgridSampling(cloud, normal_radius / 3.0);
    kiss_matcher::FasterPFH fpfh(normal_radius, fpfh_radius, thr_linearity, "L2", flags & 2);
    std::vector<Eigen::Vector3f> keypoints;
    std::vector<Eigen::VectorXf> descriptors;
    fpfh.setInputCloud(cloud);
    fpfh.ComputeFeature(keypoints, descriptors);
  } catch (const std::exception &) {
  }
  return 0;
}
