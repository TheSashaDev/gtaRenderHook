#pragma once
// SMMDB v1 loader matching samm.hpp Skeleton/Clip/ClipFrame fields.
// All integers/floats are decoded explicitly as little-endian; no host
// struct layout or alignment is part of the file format.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "samm/samm.hpp"
namespace saanim {
class Reader {
  std::vector<std::uint8_t> bytes_;
  std::size_t cursor_ = 0U;
  static constexpr std::uint32_t kMaxCount = 10000000U;
  void require(std::size_t n) {
    if (n > bytes_.size() - cursor_) throw std::runtime_error("truncated SMMDB");
  }
  std::uint32_t u32() {
    require(4U); const auto *p = bytes_.data() + cursor_; cursor_ += 4U;
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8U) |
           (static_cast<std::uint32_t>(p[2]) << 16U) | (static_cast<std::uint32_t>(p[3]) << 24U);
  }
  std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
  float f32() {
    const std::uint32_t bits = u32(); float value = 0.0F;
    static_assert(sizeof(value) == sizeof(bits), "unexpected float size");
    std::memcpy(&value, &bits, sizeof(value)); if (!std::isfinite(value)) throw std::runtime_error("non-finite SMMDB float"); return value;
  }
  std::uint64_t u64() {
    require(8U); std::uint64_t value = 0U;
    for (unsigned shift = 0U; shift < 64U; shift += 8U) value |= static_cast<std::uint64_t>(bytes_[cursor_++]) << shift;
    return value;
  }
  std::string str() {
    const std::uint32_t n = u32(); require(n);
    std::string result(reinterpret_cast<const char *>(bytes_.data() + cursor_), n); cursor_ += n; return result;
  }
  void count_ok(std::uint32_t n, const char *what) const { if (n > kMaxCount) throw std::runtime_error(std::string("SMMDB ") + what + " count too large"); }
public:
  explicit Reader(const char *path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("cannot open SMMDB");
    const std::streamoff size = input.tellg();
    if (size < 0) throw std::runtime_error("cannot size SMMDB");
    bytes_.resize(static_cast<std::size_t>(size)); input.seekg(0, std::ios::beg);
    if (!bytes_.empty()) input.read(reinterpret_cast<char *>(bytes_.data()), static_cast<std::streamsize>(bytes_.size()));
    if (!input && !bytes_.empty()) throw std::runtime_error("cannot read SMMDB");
  }
  void Load(samm::Skeleton& skeleton, std::vector<samm::Clip>& clips) {
    skeleton = samm::Skeleton{}; clips.clear();
    require(8U);
    const char expected[8] = {'S','M','M','D','B','\0','\0','\0'};
    if (std::memcmp(bytes_.data(), expected, 8U) != 0) throw std::runtime_error("bad SMMDB magic");
    cursor_ = 8U; if (u32() != 1U) throw std::runtime_error("unsupported SMMDB version");
    const std::uint32_t ns = u32(), nc = u32(); count_ok(ns, "skeleton"); count_ok(nc, "clip");
    skeleton.names.reserve(ns); skeleton.parents.reserve(ns); skeleton.saBoneIds.reserve(ns);
    skeleton.restLocalRotations.reserve(ns); skeleton.restLocalTranslations.reserve(ns);
    for (std::uint32_t i = 0U; i < ns; ++i) {
      skeleton.names.push_back(str()); const std::int32_t parent = i32();
      if (parent < -1 || parent >= static_cast<std::int32_t>(ns) || parent >= static_cast<std::int32_t>(i)) throw std::runtime_error("invalid SMMDB parent");
      skeleton.parents.push_back(parent); skeleton.saBoneIds.push_back(i32());
      skeleton.restLocalRotations.push_back(samm::Quat{f32(), f32(), f32(), f32()});
      skeleton.restLocalTranslations.push_back(samm::Vec3{f32(), f32(), f32()});
    }
    if (!skeleton.Valid()) throw std::runtime_error("invalid SMMDB skeleton");
    clips.reserve(nc);
    for (std::uint32_t ci = 0U; ci < nc; ++ci) {
      samm::Clip clip; clip.name = str(); clip.fps = f32();
      if (!std::isfinite(clip.fps) || clip.fps <= samm::kEpsilon) throw std::runtime_error("invalid SMMDB fps");
      clip.tags = static_cast<samm::MotionTag>(u32()); const std::uint32_t nf = u32(); count_ok(nf, "frame");
      const std::size_t per_frame = static_cast<std::size_t>(ns) * 28U + 28U;
      if (per_frame != 0U && static_cast<std::size_t>(nf) > (bytes_.size() - cursor_) / per_frame) throw std::runtime_error("truncated SMMDB frames");
      clip.frames.reserve(nf);
      for (std::uint32_t k = 0U; k < nf; ++k) {
        samm::ClipFrame frame; frame.localRotations.reserve(ns); frame.localTranslations.reserve(ns);
        for (std::uint32_t bone = 0U; bone < ns; ++bone) {
          frame.localRotations.push_back(samm::Quat{f32(), f32(), f32(), f32()});
          frame.localTranslations.push_back(samm::Vec3{f32(), f32(), f32()});
        }
        frame.rootTranslation = samm::Vec3{f32(), f32(), f32()}; frame.pelvisTranslation = samm::Vec3{f32(), f32(), f32()};
        (void)u32(); (void)u64(); clip.frames.push_back(std::move(frame));
      }
      clips.push_back(std::move(clip));
    }
    if (cursor_ != bytes_.size()) throw std::runtime_error("trailing SMMDB bytes");
  }
};
}
