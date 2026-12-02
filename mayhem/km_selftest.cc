// Known-answer functional tests for kiss_matcher_core (the PATCH-tier oracle; mayhem/test.sh runs it).
// Each test prints "PASS <name>" or "FAIL <name> <detail>"; test.sh requires every expected name to PASS.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include <Eigen/Geometry>
#include <kiss_matcher/KISSMatcher.hpp>
#include <kiss_matcher/points/downsampling.hpp>

namespace {

uint32_t g_state = 12345u;
float Rand01() {
  g_state = g_state * 1664525u + 1013904223u;
  return static_cast<float>((g_state >> 8) & 0xFFFFFF) / static_cast<float>(0xFFFFFF);
}

// An irregular scene: a bumpy floor plus randomly placed and sized boxes and spheres, sampled at
// ~0.1 m. Irregularity matters: FPFH needs locally distinctive geometry to match.
std::vector<Eigen::Vector3f> MakeScene() {
  std::vector<Eigen::Vector3f> pts;
  for (float x = -10; x < 10; x += 0.1f)
    for (float y = -10; y < 10; y += 0.1f)
      pts.emplace_back(x, y, 0.3f * std::sin(0.7f * x) * std::cos(0.5f * y) + 0.1f * std::sin(2.3f * x + y));
  for (int k = 0; k < 25; ++k) {
    const float bx = Rand01() * 18 - 9, by = Rand01() * 18 - 9;
    const float sx = 0.3f + Rand01() * 1.5f, sy = 0.3f + Rand01() * 1.5f, h = 0.4f + Rand01() * 2.5f;
    for (float u = 0; u < sx; u += 0.1f)
      for (float z = 0; z < h; z += 0.1f) {
        pts.emplace_back(bx + u, by, z);
        pts.emplace_back(bx + u, by + sy, z);
      }
    for (float u = 0; u < sy; u += 0.1f)
      for (float z = 0; z < h; z += 0.1f) {
        pts.emplace_back(bx, by + u, z);
        pts.emplace_back(bx + sx, by + u, z);
      }
    for (float u = 0; u < sx; u += 0.1f)
      for (float v = 0; v < sy; v += 0.1f) pts.emplace_back(bx + u, by + v, h);
  }
  for (int k = 0; k < 15; ++k) {
    const float cx = Rand01() * 18 - 9, cy = Rand01() * 18 - 9, cz = 0.5f + Rand01() * 2, r = 0.3f + Rand01();
    const int n = static_cast<int>(400 * r * r);
    for (int i = 0; i < n; ++i) {
      const float th = Rand01() * 6.2831853f, ph = std::acos(2 * Rand01() - 1);
      pts.emplace_back(cx + r * std::sin(ph) * std::cos(th), cy + r * std::sin(ph) * std::sin(th), cz + r * std::cos(ph));
    }
  }
  return pts;
}

int g_fail = 0;
void Report(const std::string &name, bool ok, const std::string &detail = "") {
  if (ok) {
    std::printf("PASS %s\n", name.c_str());
  } else {
    std::printf("FAIL %s %s\n", name.c_str(), detail.c_str());
    ++g_fail;
  }
}

double RotErrDeg(const Eigen::Matrix3d &a, const Eigen::Matrix3d &b) {
  const double c = std::max(-1.0, std::min(1.0, ((a.transpose() * b).trace() - 1.0) / 2.0));
  return std::acos(c) * 180.0 / M_PI;
}

}  // namespace

int main() {
  const Eigen::Matrix3d R_gt =
      Eigen::AngleAxisd(30.0 * M_PI / 180.0, Eigen::Vector3d::UnitZ()).toRotationMatrix();
  const Eigen::Vector3d t_gt(1.0, -2.0, 0.5);

  // 1) Voxel-grid sampling: a 10x10x10 lattice with 1 m spacing, leaf 1 m -> 1000 voxels;
  //    leaf 2 m -> 125 voxels (2x2x2 lattice points per voxel).
  {
    std::vector<Eigen::Vector3f> lattice;
    for (int x = 0; x < 10; ++x)
      for (int y = 0; y < 10; ++y)
        for (int z = 0; z < 10; ++z) lattice.emplace_back(x + 0.5f, y + 0.5f, z + 0.5f);
    const size_t n1 = kiss_matcher::VoxelgridSampling(lattice, 1.0).size();
    const size_t n2 = kiss_matcher::VoxelgridSampling(lattice, 2.0).size();
    Report("voxelgrid_counts", n1 == 1000 && n2 == 125,
           "got " + std::to_string(n1) + "/" + std::to_string(n2));
  }

  // 2) Solver on known correspondences with 20% gross outliers recovers R, t exactly.
  {
    const int N = 200;
    Eigen::Matrix<double, 3, Eigen::Dynamic> src(3, N), tgt(3, N);
    for (int i = 0; i < N; ++i) {
      src.col(i) = Eigen::Vector3d(Rand01() * 20 - 10, Rand01() * 20 - 10, Rand01() * 4);
      tgt.col(i) = R_gt * src.col(i) + t_gt;
      if (i % 5 == 0) tgt.col(i) = Eigen::Vector3d(Rand01() * 40 - 20, Rand01() * 40 - 20, Rand01() * 10);
    }
    kiss_matcher::KISSMatcher m(kiss_matcher::KISSMatcherConfig(0.3));
    const auto sol = m.solve(src, tgt);
    const double re = RotErrDeg(sol.rotation, R_gt), te = (sol.translation - t_gt).norm();
    Report("solve_gnc_known_transform", sol.valid && re < 0.5 && te < 0.05,
           "rot_err=" + std::to_string(re) + " trans_err=" + std::to_string(te));
  }

  // 3) Same with the Quatro (yaw-only) solver.
  {
    const int N = 200;
    Eigen::Matrix<double, 3, Eigen::Dynamic> src(3, N), tgt(3, N);
    for (int i = 0; i < N; ++i) {
      src.col(i) = Eigen::Vector3d(Rand01() * 20 - 10, Rand01() * 20 - 10, Rand01() * 4);
      tgt.col(i) = R_gt * src.col(i) + t_gt;
      if (i % 5 == 0) tgt.col(i) = Eigen::Vector3d(Rand01() * 40 - 20, Rand01() * 40 - 20, Rand01() * 10);
    }
    kiss_matcher::KISSMatcher m(kiss_matcher::KISSMatcherConfig(0.3, true, true));
    const auto sol = m.solve(src, tgt);
    const double re = RotErrDeg(sol.rotation, R_gt), te = (sol.translation - t_gt).norm();
    Report("solve_quatro_known_transform", sol.valid && re < 0.5 && te < 0.05,
           "rot_err=" + std::to_string(re) + " trans_err=" + std::to_string(te));
  }

  // 4) Full pipeline (estimate) registers a rotated + translated copy of a structured scene.
  {
    const auto src = MakeScene();
    std::vector<Eigen::Vector3f> tgt;
    tgt.reserve(src.size());
    for (const auto &p : src) tgt.push_back((R_gt * p.cast<double>() + t_gt).cast<float>());
    kiss_matcher::KISSMatcher m(kiss_matcher::KISSMatcherConfig(0.3));
    const auto sol = m.estimate(src, tgt);
    const double re = RotErrDeg(sol.rotation, R_gt), te = (sol.translation - t_gt).norm();
    Report("estimate_scene_known_transform", sol.valid && re < 2.0 && te < 0.3,
           "rot_err=" + std::to_string(re) + " trans_err=" + std::to_string(te) +
               " inliers=" + std::to_string(m.getNumFinalInliers()));
    Report("estimate_has_inliers", m.getNumFinalInliers() >= 5,
           "inliers=" + std::to_string(m.getNumFinalInliers()));
  }

  // 5) Invalid configuration is rejected (documented contract of KISSMatcherConfig).
  {
    bool threw = false;
    try {
      kiss_matcher::KISSMatcherConfig bad(0.001f);
    } catch (const std::exception &) {
      threw = true;
    }
    Report("config_rejects_tiny_voxel", threw);
  }
  return g_fail == 0 ? 0 : 1;
}
