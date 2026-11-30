// samm.hpp - GTA San Andreas motion matching runtime, header-only C++17.
// Uses saik's Vec3/Quat/Spring conventions; no game or Rockstar data.
// Runtime implementation by GTA SA Remaster contributors.
#pragma once

#include "saik/saik.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace samm {

using saik::Quat;
using saik::Vec3;

constexpr std::size_t kTrajectorySamples = 3U;
constexpr std::size_t kFeatureDimensions = 27U;
constexpr float kPi = saik::kPi;
constexpr float kEpsilon = 1.0e-6f;

inline float FiniteOr(float value, float fallback = 0.0f) {
    return std::isfinite(value) ? value : fallback;
}
inline Vec3 FiniteOr(const Vec3& value, const Vec3& fallback = Vec3{}) {
    return saik::IsFinite(value) ? value : fallback;
}
inline Quat FiniteOr(const Quat& value, const Quat& fallback = Quat::Identity()) {
    return saik::IsFinite(value) ? saik::Normalize(value) : fallback;
}

// ---------------------------------------------------------------------------
// Data model
// ---------------------------------------------------------------------------
struct Skeleton {
    std::vector<int> parents;
    std::vector<std::string> names;
    std::vector<int> saBoneIds;
    std::vector<Quat> restLocalRotations;
    std::vector<Vec3> restLocalTranslations;

    bool Valid() const {
        if (parents.size() != names.size() || parents.size() != saBoneIds.size()) return false;
        if (!restLocalRotations.empty() && restLocalRotations.size() != names.size()) return false;
        if (!restLocalTranslations.empty() && restLocalTranslations.size() != names.size()) return false;
        for (std::size_t bone = 0U; bone < parents.size(); ++bone) {
            if (parents[bone] < -1 || (parents[bone] >= 0 && static_cast<std::size_t>(parents[bone]) >= parents.size()) || parents[bone] == static_cast<int>(bone)) return false;
        }
        return true;
    }
    std::size_t Size() const { return names.size(); }
};

enum class MotionTag : std::uint32_t {
    None = 0U, Idle = 1U << 0U, Walk = 1U << 1U, Run = 1U << 2U,
    Sprint = 1U << 3U, Turn = 1U << 4U, Stop = 1U << 5U, Start = 1U << 6U
};
inline MotionTag operator|(MotionTag a, MotionTag b) {
    return static_cast<MotionTag>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}
inline MotionTag operator&(MotionTag a, MotionTag b) {
    return static_cast<MotionTag>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
}
inline bool HasTags(MotionTag value, MotionTag required) {
    return (static_cast<std::uint32_t>(value) & static_cast<std::uint32_t>(required)) == static_cast<std::uint32_t>(required);
}

struct FeatureSample {
    Vec3 leftFootPosition;
    Vec3 rightFootPosition;
    Vec3 leftFootVelocity;
    Vec3 rightFootVelocity;
    Vec3 hipVelocity;
    std::array<Vec3, kTrajectorySamples> futurePositions{};
    std::array<Vec3, kTrajectorySamples> futureFacing{};
};

struct FeatureConfig {
    // Group order is foot positions, foot velocities, hip velocity, future positions, future facing.
    float footPositionWeight = 1.0f;
    float footVelocityWeight = 1.0f;
    float hipVelocityWeight = 1.0f;
    float futurePositionWeight = 1.0f;
    float futureFacingWeight = 1.0f;
    std::array<float, kFeatureDimensions> mean{};
    std::array<float, kFeatureDimensions> standardDeviation{};

    FeatureConfig() { standardDeviation.fill(1.0f); }
    // Fit Holden-style offsets and one RMS standard deviation per feature
    // group. MakeFeatureVector multiplies by weight, equivalent to dividing by
    // (groupStd / weight) in the reference database.
    static FeatureConfig Fit(const std::vector<FeatureSample>& samples,
                             float footPositionWeight = 1.0f,
                             float footVelocityWeight = 1.0f,
                             float hipVelocityWeight = 1.0f,
                             float futurePositionWeight = 1.0f,
                             float futureFacingWeight = 1.0f) {
        FeatureConfig result;
        result.footPositionWeight = footPositionWeight;
        result.footVelocityWeight = footVelocityWeight;
        result.hipVelocityWeight = hipVelocityWeight;
        result.futurePositionWeight = futurePositionWeight;
        result.futureFacingWeight = futureFacingWeight;
        if (samples.empty()) { result.Sanitize(); return result; }
        const auto putThree = [](std::array<float, kFeatureDimensions>& values, std::size_t& cursor, const Vec3& input) {
            const Vec3 safe = FiniteOr(input); values[cursor++] = safe.x; values[cursor++] = safe.y; values[cursor++] = safe.z;
        };
        const auto putGround = [](std::array<float, kFeatureDimensions>& values, std::size_t& cursor, const Vec3& input) {
            const Vec3 safe = FiniteOr(input); values[cursor++] = safe.x; values[cursor++] = safe.y;
        };
        std::array<double, kFeatureDimensions> totals{};
        for (const FeatureSample& sample : samples) {
            std::array<float, kFeatureDimensions> raw{};
            std::size_t cursor = 0U;
            putThree(raw, cursor, sample.leftFootPosition);
            putThree(raw, cursor, sample.rightFootPosition);
            putThree(raw, cursor, sample.leftFootVelocity);
            putThree(raw, cursor, sample.rightFootVelocity);
            putThree(raw, cursor, sample.hipVelocity);
            for (const Vec3& point : sample.futurePositions) putGround(raw, cursor, point);
            for (const Vec3& point : sample.futureFacing) putGround(raw, cursor, point);
            for (std::size_t dimension = 0U; dimension < kFeatureDimensions; ++dimension) totals[dimension] += static_cast<double>(raw[dimension]);
        }
        const double sampleCount = static_cast<double>(samples.size());
        for (std::size_t dimension = 0U; dimension < kFeatureDimensions; ++dimension) result.mean[dimension] = static_cast<float>(totals[dimension] / sampleCount);
        const std::array<std::size_t, 5U> starts{0U, 6U, 12U, 15U, 21U};
        const std::array<std::size_t, 5U> ends{6U, 12U, 15U, 21U, 27U};
        for (std::size_t group = 0U; group < starts.size(); ++group) {
            double groupStd = 0.0;
            for (std::size_t dimension = starts[group]; dimension < ends[group]; ++dimension) {
                double variance = 0.0;
                for (const FeatureSample& sample : samples) {
                    std::array<float, kFeatureDimensions> raw{};
                    std::size_t cursor = 0U;
                    putThree(raw, cursor, sample.leftFootPosition); putThree(raw, cursor, sample.rightFootPosition);
                    putThree(raw, cursor, sample.leftFootVelocity); putThree(raw, cursor, sample.rightFootVelocity); putThree(raw, cursor, sample.hipVelocity);
                    for (const Vec3& point : sample.futurePositions) putGround(raw, cursor, point);
                    for (const Vec3& point : sample.futureFacing) putGround(raw, cursor, point);
                    const double difference = static_cast<double>(raw[dimension]) - static_cast<double>(result.mean[dimension]);
                    variance += difference * difference / sampleCount;
                }
                groupStd += std::sqrt(variance) / static_cast<double>(ends[group] - starts[group]);
            }
            const float safeStd = std::isfinite(groupStd) && groupStd > static_cast<double>(kEpsilon) ? static_cast<float>(groupStd) : 1.0f;
            for (std::size_t dimension = starts[group]; dimension < ends[group]; ++dimension) result.standardDeviation[dimension] = safeStd;
        }
        result.Sanitize();
        return result;
    }
    void Sanitize() {
        footPositionWeight = std::isfinite(footPositionWeight) && footPositionWeight >= 0.0f ? footPositionWeight : 0.0f;
        footVelocityWeight = std::isfinite(footVelocityWeight) && footVelocityWeight >= 0.0f ? footVelocityWeight : 0.0f;
        hipVelocityWeight = std::isfinite(hipVelocityWeight) && hipVelocityWeight >= 0.0f ? hipVelocityWeight : 0.0f;
        futurePositionWeight = std::isfinite(futurePositionWeight) && futurePositionWeight >= 0.0f ? futurePositionWeight : 0.0f;
        futureFacingWeight = std::isfinite(futureFacingWeight) && futureFacingWeight >= 0.0f ? futureFacingWeight : 0.0f;
        for (std::size_t index = 0U; index < kFeatureDimensions; ++index) {
            mean[index] = FiniteOr(mean[index]);
            standardDeviation[index] = std::isfinite(standardDeviation[index]) && standardDeviation[index] > kEpsilon ? standardDeviation[index] : 1.0f;
        }
    }
};

struct FeatureVector {
    std::array<float, kFeatureDimensions> values{};
};

inline void StoreVec(std::array<float, kFeatureDimensions>& out, std::size_t& cursor, const Vec3& value) {
    const Vec3 safe = FiniteOr(value);
    out[cursor++] = safe.x; out[cursor++] = safe.y; out[cursor++] = safe.z;
}
inline void StoreGroundVec(std::array<float, kFeatureDimensions>& out, std::size_t& cursor, const Vec3& value) {
    const Vec3 safe = FiniteOr(value);
    out[cursor++] = safe.x; out[cursor++] = safe.y; // GTA SA is Z-up; trajectories are ground-plane 2D.
}
inline FeatureVector MakeFeatureVector(const FeatureSample& sample, FeatureConfig config) {
    config.Sanitize();
    FeatureVector out;
    std::size_t cursor = 0U;
    StoreVec(out.values, cursor, sample.leftFootPosition);
    StoreVec(out.values, cursor, sample.rightFootPosition);
    StoreVec(out.values, cursor, sample.leftFootVelocity);
    StoreVec(out.values, cursor, sample.rightFootVelocity);
    StoreVec(out.values, cursor, sample.hipVelocity);
    for (std::size_t point = 0U; point < kTrajectorySamples; ++point) StoreGroundVec(out.values, cursor, sample.futurePositions[point]);
    for (std::size_t point = 0U; point < kTrajectorySamples; ++point) StoreGroundVec(out.values, cursor, sample.futureFacing[point]);
    const std::array<float, 5U> weights{config.footPositionWeight, config.footVelocityWeight, config.hipVelocityWeight,
                                         config.futurePositionWeight, config.futureFacingWeight};
    const std::array<std::size_t, 5U> starts{0U, 6U, 12U, 15U, 21U};
    const std::array<std::size_t, 5U> ends{6U, 12U, 15U, 21U, 27U};
    for (std::size_t group = 0U; group < weights.size(); ++group) {
        for (std::size_t index = starts[group]; index < ends[group]; ++index) {
            out.values[index] = (out.values[index] - config.mean[index]) / config.standardDeviation[index] * weights[group];
            out.values[index] = FiniteOr(out.values[index]);
        }
    }
    return out;
}


struct ClipFrame {
    std::vector<Quat> localRotations;
    std::vector<Vec3> localTranslations;
    Vec3 rootTranslation;
    Vec3 pelvisTranslation;
    FeatureSample feature;
    bool hasFeature = false;
};
struct Clip {
    std::string name;
    float fps = 60.0f;
    std::vector<ClipFrame> frames;
    MotionTag tags = MotionTag::None;
    bool wetGroundVariant = false;
};
struct ClipRange { std::size_t first = 0U; std::size_t count = 0U; };
struct DatabaseFrame {
    std::vector<Quat> localRotations;
    std::vector<Vec3> localTranslations;
    Vec3 rootTranslation;
    Vec3 pelvisTranslation;
    FeatureVector feature;
    MotionTag tags = MotionTag::None;
    bool wetGroundVariant = false;
    std::size_t clipIndex = 0U;
    std::size_t frameInClip = 0U;
};

// ---------------------------------------------------------------------------
// Production feature extraction from local clip poses.
// ---------------------------------------------------------------------------
struct FeatureExtractionConfig {
    std::size_t leftFoot = 0U;
    std::size_t rightFoot = 0U;
    std::size_t hip = 0U;
};

inline bool ValidBoneIndex(const Skeleton& skeleton, std::size_t bone) {
    return bone < skeleton.Size();
}

inline void ComputeWorldPose(const Skeleton& skeleton, const ClipFrame& frame,
                             std::vector<Vec3>& positions, std::vector<Quat>& rotations) {
    const std::size_t count = skeleton.Size();
    positions.assign(count, Vec3{});
    rotations.assign(count, Quat::Identity());
    for (std::size_t bone = 0U; bone < count; ++bone) {
        const Vec3 localPosition = bone < frame.localTranslations.size() ? FiniteOr(frame.localTranslations[bone]) : Vec3{};
        const Quat localRotation = bone < frame.localRotations.size() ? FiniteOr(frame.localRotations[bone]) : Quat::Identity();
        const int parent = skeleton.parents[bone];
        if (parent < 0) {
            positions[bone] = FiniteOr(frame.rootTranslation) + localPosition;
            rotations[bone] = localRotation;
        } else {
            const std::size_t parentIndex = static_cast<std::size_t>(parent);
            positions[bone] = positions[parentIndex] + saik::Rotate(rotations[parentIndex], localPosition);
            rotations[bone] = saik::Normalize(rotations[parentIndex] * localRotation);
        }
    }
}

inline FeatureSample ExtractFeatureSample(const Skeleton& skeleton,
                                          const Clip& clip,
                                          std::size_t frameIndex,
                                          const FeatureExtractionConfig& bones) {
    FeatureSample result;
    if (!skeleton.Valid() || clip.frames.empty() || frameIndex >= clip.frames.size() ||
        !ValidBoneIndex(skeleton, bones.leftFoot) || !ValidBoneIndex(skeleton, bones.rightFoot) ||
        !ValidBoneIndex(skeleton, bones.hip)) return result;
    const std::size_t last = clip.frames.size() - 1U;
    std::vector<std::vector<Vec3>> allPositions(clip.frames.size());
    std::vector<std::vector<Quat>> allRotations(clip.frames.size());
    for (std::size_t index = 0U; index < clip.frames.size(); ++index)
        ComputeWorldPose(skeleton, clip.frames[index], allPositions[index], allRotations[index]);
    const std::vector<Vec3>& world = allPositions[frameIndex];
    const std::vector<Quat>& rotations = allRotations[frameIndex];
    const Vec3 rootPosition = world[0U];
    const Quat inverseRoot = saik::Conjugate(rotations[0U]);
    const auto CharacterPosition = [&](std::size_t bone, std::size_t index) {
        return saik::Rotate(saik::Conjugate(allRotations[index][0U]), allPositions[index][bone] - allPositions[index][0U]);
    };
    result.leftFootPosition = CharacterPosition(bones.leftFoot, frameIndex);
    result.rightFootPosition = CharacterPosition(bones.rightFoot, frameIndex);
    const float fps = std::isfinite(clip.fps) && clip.fps > kEpsilon ? clip.fps : 60.0f;
    const float inverseDt = fps > kEpsilon ? fps : 60.0f;
    const std::size_t previous = frameIndex == 0U ? 0U : frameIndex - 1U;
    const std::size_t next = frameIndex == last ? last : frameIndex + 1U;
    const float derivativeScale = (previous == next) ? 0.0f : (previous == frameIndex ? inverseDt : (next == frameIndex ? inverseDt : 0.5f * inverseDt));
    const auto CharacterVelocity = [&](std::size_t bone) {
        const Vec3 delta = allPositions[next][bone] - allPositions[previous][bone];
        return saik::Rotate(inverseRoot, delta) * derivativeScale;
    };
    result.leftFootVelocity = CharacterVelocity(bones.leftFoot);
    result.rightFootVelocity = CharacterVelocity(bones.rightFoot);
    result.hipVelocity = CharacterVelocity(bones.hip);
    const std::array<std::size_t, kTrajectorySamples> offsets{20U, 40U, 60U};
    for (std::size_t sample = 0U; sample < kTrajectorySamples; ++sample) {
        const std::size_t future = (std::min)(frameIndex + offsets[sample], last);
        result.futurePositions[sample] = saik::Rotate(inverseRoot, allPositions[future][0U] - rootPosition);
        const Vec3 futureFacing = saik::Rotate(inverseRoot, saik::Rotate(allRotations[future][0U], Vec3{0.0f, 1.0f, 0.0f}));
        result.futureFacing[sample] = futureFacing;
    }
    (void)rootPosition;
    return result;
}

inline std::vector<FeatureSample> ExtractFeatureSamples(const Skeleton& skeleton,
                                                         const Clip& clip,
                                                         const FeatureExtractionConfig& bones) {
    std::vector<FeatureSample> result;
    result.reserve(clip.frames.size());
    for (std::size_t frame = 0U; frame < clip.frames.size(); ++frame)
        result.push_back(ExtractFeatureSample(skeleton, clip, frame, bones));
    return result;
}

// ---------------------------------------------------------------------------
// Database and exact AABB search
// ---------------------------------------------------------------------------
struct SearchFilter {
    MotionTag requiredTags = MotionTag::None;
    MotionTag forbiddenTags = MotionTag::None;
    std::optional<bool> wetGroundVariant;
    std::size_t skipFramesNearClipEnds = 0U;
    std::size_t currentFrame = std::numeric_limits<std::size_t>::max();
    float currentFrameBias = 0.0f;
};
struct SearchQuery { FeatureVector feature; SearchFilter filter; };
struct SearchResult { std::size_t frame = std::numeric_limits<std::size_t>::max(); float cost = std::numeric_limits<float>::infinity(); bool found = false; };

class Database {
public:
    std::vector<DatabaseFrame> frames;
    std::vector<ClipRange> clipRanges;
    FeatureConfig featureConfig;

    void Clear() { frames.clear(); clipRanges.clear(); m_nodes.clear(); m_largeNodes.clear(); }
    bool Build(const std::vector<Clip>& clips, FeatureConfig config = FeatureConfig{}, bool configIsFitted = true) {
        Clear(); featureConfig = config; featureConfig.Sanitize();
        (void)configIsFitted;
        for (std::size_t clipIndex = 0U; clipIndex < clips.size(); ++clipIndex) {
            ClipRange range{frames.size(), clips[clipIndex].frames.size()}; clipRanges.push_back(range);
            for (std::size_t frameIndex = 0U; frameIndex < clips[clipIndex].frames.size(); ++frameIndex) {
                const ClipFrame& source = clips[clipIndex].frames[frameIndex]; DatabaseFrame destination;
                destination.localRotations = source.localRotations; destination.localTranslations = source.localTranslations;
                destination.rootTranslation = FiniteOr(source.rootTranslation); destination.pelvisTranslation = FiniteOr(source.pelvisTranslation);
                destination.feature = source.hasFeature ? MakeFeatureVector(source.feature, featureConfig) : FeatureVector{};
                destination.tags = clips[clipIndex].tags; destination.wetGroundVariant = clips[clipIndex].wetGroundVariant;
                destination.clipIndex = clipIndex; destination.frameInClip = frameIndex; frames.push_back(std::move(destination));
            }
        }
        BuildIndex(); return true;
    }
    // Holden's reference uses a two-level, regular 16/64-frame AABB index.
    // It is deliberately immutable after BuildIndex so Search has no heap work.
    bool BuildFromClips(const std::vector<Clip>& clips, const Skeleton& skeleton,
                       const FeatureExtractionConfig& extraction,
                       FeatureConfig config = FeatureConfig{}) {
        std::vector<Clip> prepared = clips;
        std::vector<FeatureSample> allSamples;
        for (Clip& clip : prepared) {
            std::vector<FeatureSample> samples = ExtractFeatureSamples(skeleton, clip, extraction);
            allSamples.insert(allSamples.end(), samples.begin(), samples.end());
            for (std::size_t frame = 0U; frame < clip.frames.size(); ++frame) {
                clip.frames[frame].feature = samples[frame];
                clip.frames[frame].hasFeature = true;
            }
        }
        config = FeatureConfig::Fit(allSamples, config.footPositionWeight, config.footVelocityWeight,
                                    config.hipVelocityWeight, config.futurePositionWeight,
                                    config.futureFacingWeight);
        return Build(prepared, config, false);
    }

    void BuildIndex(std::size_t blockSize = 16U) {
        (void)blockSize; // Kept for source compatibility; the index is fixed at 16/64.
        m_nodes.clear();
        m_largeNodes.clear();
        if (frames.empty()) return;
        BuildBlocks(m_nodes, 16U);
        BuildBlocks(m_largeNodes, 64U);
    }
    SearchResult BruteForce(const SearchQuery& query) const { return SearchRange(query, false); }
    SearchResult Search(const SearchQuery& query) const { return SearchRange(query, true); }
    const std::vector<ClipRange>& Ranges() const { return clipRanges; }

private:
    struct Node { std::array<float, kFeatureDimensions> minimum{}; std::array<float, kFeatureDimensions> maximum{}; std::size_t first = 0U; std::size_t count = 0U; int left = -1; int right = -1; MotionTag tagOr = MotionTag::None; MotionTag tagAnd = static_cast<MotionTag>(~0U); bool hasWet = false; bool hasDry = false; std::size_t minimumIndex = 0U; };
    std::vector<Node> m_nodes;       // small (16-frame) bounds
    std::vector<Node> m_largeNodes;  // large (64-frame) bounds
    std::size_t m_blockSize = 16U;

    void BuildBlocks(std::vector<Node>& blocks, std::size_t blockSize) {
        for (std::size_t first = 0U; first < frames.size(); first += blockSize) {
            const std::size_t count = (std::min)(blockSize, frames.size() - first);
            Node node;
            node.first = first;
            node.count = count;
            node.minimumIndex = first;
            node.minimum.fill(std::numeric_limits<float>::infinity());
            node.maximum.fill(-std::numeric_limits<float>::infinity());
            for (std::size_t index = first; index < first + count; ++index) {
                for (std::size_t dimension = 0U; dimension < kFeatureDimensions; ++dimension) {
                    node.minimum[dimension] = (std::min)(node.minimum[dimension], frames[index].feature.values[dimension]);
                    node.maximum[dimension] = (std::max)(node.maximum[dimension], frames[index].feature.values[dimension]);
                }
                node.tagOr = node.tagOr | frames[index].tags;
                node.tagAnd = node.tagAnd & frames[index].tags;
                node.hasWet = node.hasWet || frames[index].wetGroundVariant;
                node.hasDry = node.hasDry || !frames[index].wetGroundVariant;
            }
            blocks.push_back(node);
        }
    }

    int BuildNode(std::size_t first, std::size_t count) {
        Node node; node.first = first; node.count = count; node.minimumIndex = first;
        node.minimum.fill(std::numeric_limits<float>::infinity()); node.maximum.fill(-std::numeric_limits<float>::infinity());
        node.tagAnd = static_cast<MotionTag>(~0U);
        for (std::size_t index = first; index < first + count; ++index) {
            for (std::size_t dimension = 0U; dimension < kFeatureDimensions; ++dimension) { node.minimum[dimension] = (std::min)(node.minimum[dimension], frames[index].feature.values[dimension]); node.maximum[dimension] = (std::max)(node.maximum[dimension], frames[index].feature.values[dimension]); }
            node.tagOr = node.tagOr | frames[index].tags; node.tagAnd = node.tagAnd & frames[index].tags; node.hasWet = node.hasWet || frames[index].wetGroundVariant; node.hasDry = node.hasDry || !frames[index].wetGroundVariant;
        }
        const int result = static_cast<int>(m_nodes.size()); m_nodes.push_back(node);
        if (count > m_blockSize) {
            const std::size_t leftCount = count / 2U; const int left = BuildNode(first, leftCount); const int right = BuildNode(first + leftCount, count - leftCount);
            m_nodes[static_cast<std::size_t>(result)].left = left; m_nodes[static_cast<std::size_t>(result)].right = right;
            m_nodes[static_cast<std::size_t>(result)].count = count;
        }
        return result;
    }
    static bool Accept(const DatabaseFrame& frame, std::size_t index, const SearchFilter& filter, const std::vector<ClipRange>& ranges) {
        if (!HasTags(frame.tags, filter.requiredTags)) return false;
        if ((static_cast<std::uint32_t>(frame.tags) & static_cast<std::uint32_t>(filter.forbiddenTags)) != 0U) return false;
        if (filter.wetGroundVariant.has_value() && frame.wetGroundVariant != filter.wetGroundVariant.value()) return false;
        if (frame.clipIndex >= ranges.size()) return false;
        const ClipRange& range = ranges[frame.clipIndex];
        const std::size_t distanceToStart = frame.frameInClip;
        const std::size_t distanceToEnd = range.count > frame.frameInClip ? range.count - 1U - frame.frameInClip : 0U;
        if (distanceToStart < filter.skipFramesNearClipEnds || distanceToEnd < filter.skipFramesNearClipEnds) return false;
        (void)index; return true;
    }
    float Cost(const DatabaseFrame& frame, std::size_t index, const SearchQuery& query, float cutoff = std::numeric_limits<float>::infinity()) const {
        double total = 0.0;
        const bool cutoffEnabled = std::isfinite(cutoff);
        const double cutoffValue = static_cast<double>(cutoff);
        const double cutoffThreshold = cutoffValue == 0.0 ? 0.0 :
            cutoffValue + (std::nextafter(cutoffValue, std::numeric_limits<double>::infinity()) - cutoffValue) * 0.5;
        for (std::size_t dimension = 0U; dimension < kFeatureDimensions; ++dimension) {
            const float difference = FiniteOr(frame.feature.values[dimension] - query.feature.values[dimension]);
            total += static_cast<double>(difference) * static_cast<double>(difference);
            if (cutoffEnabled && total > cutoffThreshold) return std::numeric_limits<float>::max();
        }
        if (query.filter.currentFrame != std::numeric_limits<std::size_t>::max() && std::isfinite(query.filter.currentFrameBias) && query.filter.currentFrameBias > 0.0f) {
            const std::size_t distance = index > query.filter.currentFrame ? index - query.filter.currentFrame : query.filter.currentFrame - index;
            total += static_cast<double>(query.filter.currentFrameBias) * static_cast<double>(distance);
        }
        return std::isfinite(total) && total <= static_cast<double>(std::numeric_limits<float>::max()) ? static_cast<float>(total) : std::numeric_limits<float>::max();
    }
    SearchResult SearchRange(const SearchQuery& query, bool accelerated) const {
        SearchResult result;
        if (frames.empty()) return result;
        const auto better = [](float candidateCost, std::size_t candidate, float bestCost, std::size_t best) {
            return candidateCost < bestCost || (candidateCost == bestCost && candidate < best);
        };
        auto visit = [&](std::size_t index, SearchResult& best) {
            if (!Accept(frames[index], index, query.filter, clipRanges)) return;
            const float candidateCost = Cost(frames[index], index, query, best.found ? best.cost : std::numeric_limits<float>::infinity()); if (!best.found || better(candidateCost, index, best.cost, best.frame)) { best.frame = index; best.cost = candidateCost; best.found = true; }
        };
        if (!accelerated || m_nodes.empty()) {
            for (std::size_t index = 0U; index < frames.size(); ++index) visit(index, result);
            return result;
        }
        // The large test is a cheap reject before the small test. Bounds are
        // conservative even when a block crosses a clip boundary; Accept still
        // applies every per-frame filter. No priority_queue or vector growth is
        // allowed here (Search is called from the game frame loop).
        const auto usable = [&](const Node& node) {
            if (!HasTags(node.tagOr, query.filter.requiredTags)) return false;
            if ((static_cast<std::uint32_t>(node.tagAnd) & static_cast<std::uint32_t>(query.filter.forbiddenTags)) != 0U) return false;
            if (query.filter.wetGroundVariant.has_value() && ((!query.filter.wetGroundVariant.value() && !node.hasDry) || (query.filter.wetGroundVariant.value() && !node.hasWet))) return false;
            return true;
        };
        const auto testSmall = [&](const Node& node) {
            if (!usable(node)) return;
            const float bound = LowerBound(node, query, result.found ? result.cost : std::numeric_limits<float>::infinity());
            if (result.found && bound > result.cost) return;
            for (std::size_t index = node.first; index < node.first + node.count; ++index) visit(index, result);
        };
        for (const Node& large : m_largeNodes) {
            if (!usable(large)) continue;
            const float largeBound = LowerBound(large, query, result.found ? result.cost : std::numeric_limits<float>::infinity());
            if (result.found && largeBound > result.cost) continue;
            const std::size_t firstSmall = large.first / 16U;
            const std::size_t lastSmall = (large.first + large.count - 1U) / 16U;
            for (std::size_t block = firstSmall; block <= lastSmall; ++block) testSmall(m_nodes[block]);
        }
        return result;
    }
    float LowerBound(const Node& node, const SearchQuery& query, float cutoff = std::numeric_limits<float>::infinity()) const {
        double total = 0.0;
        const bool cutoffEnabled = std::isfinite(cutoff);
        const double cutoffValue = static_cast<double>(cutoff);
        const double cutoffThreshold = cutoffValue == 0.0 ? 0.0 :
            cutoffValue + (std::nextafter(cutoffValue, std::numeric_limits<double>::infinity()) - cutoffValue) * 0.5;
        for (std::size_t dimension = 0U; dimension < kFeatureDimensions; ++dimension) {
            const float value = query.feature.values[dimension];
            const float distance = value < node.minimum[dimension] ? node.minimum[dimension] - value : (value > node.maximum[dimension] ? value - node.maximum[dimension] : 0.0f);
            total += static_cast<double>(distance) * static_cast<double>(distance);
            if (cutoffEnabled && total > cutoffThreshold) return std::numeric_limits<float>::max();
        }
        if (query.filter.currentFrame != std::numeric_limits<std::size_t>::max() && std::isfinite(query.filter.currentFrameBias) && query.filter.currentFrameBias > 0.0f) {
            const std::size_t low = node.first; const std::size_t high = node.first + node.count - 1U; std::size_t distance = 0U;
            if (query.filter.currentFrame < low) distance = low - query.filter.currentFrame; else if (query.filter.currentFrame > high) distance = query.filter.currentFrame - high;
            total += static_cast<double>(query.filter.currentFrameBias) * static_cast<double>(distance);
        }
        return total <= static_cast<double>(std::numeric_limits<float>::max()) ? static_cast<float>(total) : std::numeric_limits<float>::max();
    }
};

// ---------------------------------------------------------------------------
// Exact critically damped springs, inertialization and trajectory prediction
// ---------------------------------------------------------------------------
struct SpringVec3 {
    saik::Spring x, y, z;
    void Reset(const Vec3& value = Vec3{}) { x.Reset(FiniteOr(value.x)); y.Reset(FiniteOr(value.y)); z.Reset(FiniteOr(value.z)); }
    Vec3 Value() const { return {x.value, y.value, z.value}; }
    Vec3 Velocity() const { return {x.velocity, y.velocity, z.velocity}; }
    Vec3 Update(const Vec3& goal, float halflife, float dt) { return {x.Update(FiniteOr(goal.x), halflife, dt), y.Update(FiniteOr(goal.y), halflife, dt), z.Update(FiniteOr(goal.z), halflife, dt)}; }
};
inline float DecaySpringDamperExact(float value, float velocity, float halflife, float dt, float goal = 0.0f) {
    saik::Spring spring; spring.value = FiniteOr(value); spring.velocity = FiniteOr(velocity); return spring.Update(FiniteOr(goal), halflife, dt);
}

struct Pose { std::vector<Quat> localRotations; std::vector<Vec3> localTranslations; Vec3 rootTranslation; Quat rootRotation = Quat::Identity(); };
struct PoseVelocity { std::vector<Vec3> localLinear; std::vector<Vec3> localAngular; Vec3 rootLinear; Vec3 rootAngular; };

inline Vec3 QuaternionLog(const Quat& input) {
    Quat q = saik::Normalize(input); if (q.w < 0.0f) q = {-q.x, -q.y, -q.z, -q.w}; const float magnitude = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z); if (!(magnitude > kEpsilon) || !std::isfinite(magnitude)) return {};
    const float angle = 2.0f * std::atan2(magnitude, q.w); return Vec3{q.x, q.y, q.z} * (angle / magnitude);
}
inline Quat QuaternionExp(const Vec3& vector) {
    const float angle = saik::Length(vector); if (!std::isfinite(angle) || !(angle > kEpsilon)) return Quat::Identity(); return saik::FromAxisAngle(vector * (1.0f / angle), angle);
}

class Inertializer {
public:
    explicit Inertializer(float halflife = 0.12f) : m_halflife(halflife) {}
    void SetHalflife(float value) { m_halflife = std::isfinite(value) && value > kEpsilon ? value : 0.0f; }
    void Reset(const Pose& pose) {
        EnsureSize(pose.localRotations.size());
        m_output = pose;
        m_initialized = true;
        ClearOffsets();
    }
    void BeginTransition(const Pose& oldPose, const Pose& newPose, const PoseVelocity& oldVelocity = PoseVelocity{}, const PoseVelocity& newVelocity = PoseVelocity{}) {
        EnsureSize(newPose.localRotations.size());
        m_output = newPose;
        m_initialized = true;
        const Vec3 oldRoot = FiniteOr(oldPose.rootTranslation);
        const Vec3 newRoot = FiniteOr(newPose.rootTranslation);
        const Vec3 composedRoot = oldRoot + m_root.Value();
        m_root.Reset(composedRoot - newRoot);
        const Quat oldRootRotation = FiniteOr(oldPose.rootRotation);
        const Quat newRootRotation = FiniteOr(newPose.rootRotation);
        m_rootRotation.Reset(QuaternionLog(QuaternionExp(m_rootRotation.Value()) * oldRootRotation * saik::Conjugate(newRootRotation)));
        m_root.x.velocity = FiniteOr(m_root.x.velocity + oldVelocity.rootLinear.x - newVelocity.rootLinear.x);
        m_root.y.velocity = FiniteOr(m_root.y.velocity + oldVelocity.rootLinear.y - newVelocity.rootLinear.y);
        m_root.z.velocity = FiniteOr(m_root.z.velocity + oldVelocity.rootLinear.z - newVelocity.rootLinear.z);
        m_rootRotation.x.velocity = FiniteOr(m_rootRotation.x.velocity + oldVelocity.rootAngular.x - newVelocity.rootAngular.x);
        m_rootRotation.y.velocity = FiniteOr(m_rootRotation.y.velocity + oldVelocity.rootAngular.y - newVelocity.rootAngular.y);
        m_rootRotation.z.velocity = FiniteOr(m_rootRotation.z.velocity + oldVelocity.rootAngular.z - newVelocity.rootAngular.z);
        for (std::size_t bone = 0U; bone < m_offsets.size(); ++bone) {
            const Vec3 previousPosition = bone < oldPose.localTranslations.size() ? FiniteOr(oldPose.localTranslations[bone]) : Vec3{};
            const Vec3 targetPosition = bone < newPose.localTranslations.size() ? FiniteOr(newPose.localTranslations[bone]) : Vec3{};
            m_offsets[bone].position.Reset(previousPosition + m_offsets[bone].position.Value() - targetPosition);
            const Quat previous = bone < oldPose.localRotations.size() ? FiniteOr(oldPose.localRotations[bone]) : Quat::Identity();
            const Quat target = bone < newPose.localRotations.size() ? FiniteOr(newPose.localRotations[bone]) : Quat::Identity();
            m_offsets[bone].rotation.Reset(QuaternionLog(QuaternionExp(m_offsets[bone].rotation.Value()) * previous * saik::Conjugate(target)));
            const Vec3 oldLinear = bone < oldVelocity.localLinear.size() ? oldVelocity.localLinear[bone] : Vec3{};
            const Vec3 newLinear = bone < newVelocity.localLinear.size() ? newVelocity.localLinear[bone] : Vec3{};
            m_offsets[bone].position.x.velocity = FiniteOr(m_offsets[bone].position.x.velocity + oldLinear.x - newLinear.x);
            m_offsets[bone].position.y.velocity = FiniteOr(m_offsets[bone].position.y.velocity + oldLinear.y - newLinear.y);
            m_offsets[bone].position.z.velocity = FiniteOr(m_offsets[bone].position.z.velocity + oldLinear.z - newLinear.z);
            const Vec3 oldAngular = bone < oldVelocity.localAngular.size() ? oldVelocity.localAngular[bone] : Vec3{};
            const Vec3 newAngular = bone < newVelocity.localAngular.size() ? newVelocity.localAngular[bone] : Vec3{};
            m_offsets[bone].rotation.x.velocity = FiniteOr(m_offsets[bone].rotation.x.velocity + oldAngular.x - newAngular.x);
            m_offsets[bone].rotation.y.velocity = FiniteOr(m_offsets[bone].rotation.y.velocity + oldAngular.y - newAngular.y);
            m_offsets[bone].rotation.z.velocity = FiniteOr(m_offsets[bone].rotation.z.velocity + oldAngular.z - newAngular.z);
        }
    }
    // Reuses internal vectors after the first transition. The returned reference
    // remains valid until the next call and is the API intended for SA's tick.
    const Pose& UpdateInto(const Pose& target, float dt) {
        if (!m_initialized) Reset(target);
        EnsureSize(target.localRotations.size());
        m_output.rootTranslation = FiniteOr(target.rootTranslation) + m_root.Update(Vec3{}, m_halflife, dt);
        m_output.rootRotation = QuaternionExp(m_rootRotation.Update(Vec3{}, m_halflife, dt)) * FiniteOr(target.rootRotation);
        m_output.localTranslations.resize(target.localTranslations.size());
        m_output.localRotations.resize(target.localRotations.size());
        for (std::size_t bone = 0U; bone < target.localRotations.size(); ++bone) {
            const Vec3 position = m_offsets[bone].position.Update(Vec3{}, m_halflife, dt);
            const Vec3 rotation = m_offsets[bone].rotation.Update(Vec3{}, m_halflife, dt);
            if (bone < target.localTranslations.size()) m_output.localTranslations[bone] = FiniteOr(target.localTranslations[bone]) + position;
            m_output.localRotations[bone] = QuaternionExp(rotation) * FiniteOr(target.localRotations[bone]);
        }
        return m_output;
    }
    Pose Update(const Pose& target, float dt) { return UpdateInto(target, dt); }
private:
    struct Offset { SpringVec3 position; SpringVec3 rotation; };
    float m_halflife = 0.12f; SpringVec3 m_root; SpringVec3 m_rootRotation; std::vector<Offset> m_offsets; Pose m_output; bool m_initialized = false;
    void EnsureSize(std::size_t size) {
        if (m_offsets.size() < size) m_offsets.resize(size);
        if (m_output.localRotations.capacity() < size) m_output.localRotations.reserve(size);
        if (m_output.localTranslations.capacity() < size) m_output.localTranslations.reserve(size);
    }
    void ClearOffsets() { m_root.Reset(); m_rootRotation.Reset(); for (Offset& offset : m_offsets) { offset.position.Reset(); offset.rotation.Reset(); } }
};

struct TrajectoryState { Vec3 position; Vec3 velocity; Vec3 facing{0.0f, 1.0f, 0.0f}; std::array<Vec3, kTrajectorySamples> predictedPositions{}; std::array<Vec3, kTrajectorySamples> predictedFacing{}; };
class TrajectoryController {
public:
    explicit TrajectoryController(float halflife = 0.18f) : m_halflife(halflife) { m_velocity.Reset(); m_facing.Reset(Vec3{0.0f, 1.0f, 0.0f}); }
    void SetHalflife(float halflife) noexcept { if (std::isfinite(halflife) && halflife > kEpsilon) m_halflife = halflife; }
    float Halflife() const noexcept { return m_halflife; }
    void Reset(const Vec3& position = Vec3{}, const Vec3& facing = Vec3{0.0f, 1.0f, 0.0f}) { m_position = FiniteOr(position); m_velocity.Reset(); m_velocity.Update(Vec3{}, 0.0f, 0.0f); m_facing.Reset(saik::NormalizeOr(facing, Vec3{0.0f, 1.0f, 0.0f})); }
    TrajectoryState Update(const Vec3& desiredVelocity, const Vec3& desiredFacing, float dt, const std::array<float, kTrajectorySamples>& futureSeconds = {0.333333f, 0.666667f, 1.0f}) {
        const float safeDt = std::isfinite(dt) && dt > 0.0f ? dt : 0.0f;
        const Vec3 velocity = m_velocity.Update(FiniteOr(desiredVelocity), m_halflife, safeDt);
        Vec3 facing = m_facing.Update(saik::NormalizeOr(FiniteOr(desiredFacing), Vec3{0.0f, 1.0f, 0.0f}), m_halflife, safeDt);
        facing = saik::NormalizeOr(facing, Vec3{0.0f, 1.0f, 0.0f});
        m_position = FiniteOr(m_position + velocity * safeDt, m_position);
        TrajectoryState result; result.position = m_position; result.velocity = FiniteOr(velocity); result.facing = facing;
        for (std::size_t sample = 0U; sample < kTrajectorySamples; ++sample) {
            const float time = std::isfinite(futureSeconds[sample]) && futureSeconds[sample] >= 0.0f ? futureSeconds[sample] : 0.0f;
            result.predictedPositions[sample] = FiniteOr(m_position + velocity * time, m_position);
            result.predictedFacing[sample] = facing;
        }
        return result;
    }
private:
    float m_halflife = 0.18f; Vec3 m_position; SpringVec3 m_velocity; SpringVec3 m_facing;
};

// ---------------------------------------------------------------------------
// Text BVH loader (HIERARCHY/MOTION; arbitrary channel order, including ZXY/XYZ)
// ---------------------------------------------------------------------------
struct BvhNode { std::string name; int parent = -1; Vec3 offset; std::vector<std::string> channels; };
struct BvhSkeleton {
    std::vector<BvhNode> nodes;
    std::vector<Quat> restLocalRotations;
    bool Valid() const {
        if (nodes.empty() || restLocalRotations.size() != nodes.size()) return false;
        for (std::size_t index = 0U; index < nodes.size(); ++index) {
            const int parent = nodes[index].parent;
            if (parent < -1 || static_cast<std::size_t>(parent) >= nodes.size() || parent == static_cast<int>(index) || (parent >= 0 && parent >= static_cast<int>(index))) return false;
            if (!saik::IsFinite(nodes[index].offset) || !saik::IsFinite(restLocalRotations[index])) return false;
        }
        return nodes[0U].parent == -1;
    }
};
struct BvhFrame { std::vector<Quat> localRotations; Vec3 rootTranslation; };
struct BvhClip { BvhSkeleton skeleton; float frameTime = 1.0f / 60.0f; std::vector<BvhFrame> frames; };

class BvhLoader {
public:
    bool Load(const std::string& text, BvhClip& output, std::string* error = nullptr) const {
        try { m_tokens = Tokenize(text); m_cursor = 0U; output = BvhClip{}; Expect("HIERARCHY"); ParseRoot(output.skeleton, -1); Expect("MOTION"); Expect("Frames"); const std::size_t frameCount = ParseSize(); Expect("Frame"); Expect("Time"); output.frameTime = ParseFloat(); if (!(output.frameTime > 0.0f) || !std::isfinite(output.frameTime)) throw std::runtime_error("invalid frame time"); for (std::size_t frame = 0U; frame < frameCount; ++frame) { BvhFrame sample; sample.localRotations.assign(output.skeleton.nodes.size(), Quat::Identity()); for (std::size_t node = 0U; node < output.skeleton.nodes.size(); ++node) { float x = 0.0f; float y = 0.0f; float z = 0.0f; Quat rotation = Quat::Identity(); for (const std::string& channel : output.skeleton.nodes[node].channels) { const float value = ParseFloat(); const std::string lowered = Lower(channel); if (lowered == "xposition") x = value; else if (lowered == "yposition") y = value; else if (lowered == "zposition") z = value; else if (lowered == "xrotation") rotation = rotation * saik::FromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, value * (kPi / 180.0f)); else if (lowered == "yrotation") rotation = rotation * saik::FromAxisAngle(Vec3{0.0f, 1.0f, 0.0f}, value * (kPi / 180.0f)); else if (lowered == "zrotation") rotation = rotation * saik::FromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, value * (kPi / 180.0f)); } sample.localRotations[node] = saik::Normalize(rotation); if (node == 0U) sample.rootTranslation = FiniteOr(Vec3{x, y, z}); } output.frames.push_back(std::move(sample)); } if (m_cursor != m_tokens.size()) throw std::runtime_error("trailing BVH tokens"); return true; } catch (const std::exception& exception) { if (error != nullptr) *error = exception.what(); output = BvhClip{}; return false; }
    }
private:
    mutable std::vector<std::string> m_tokens; mutable std::size_t m_cursor = 0U;
    static std::vector<std::string> Tokenize(const std::string& text) { std::vector<std::string> result; std::string token; for (char character : text) { if (std::isspace(static_cast<unsigned char>(character)) != 0 || character == '{' || character == '}') { if (!token.empty()) { result.push_back(token); token.clear(); } if (character == '{' || character == '}') result.emplace_back(1U, character); } else token.push_back(character); } if (!token.empty()) result.push_back(token); return result; }
    static std::string Lower(std::string value) { for (char& character : value) character = static_cast<char>(std::tolower(static_cast<unsigned char>(character))); return value; }
    const std::string& Peek() const { if (m_cursor >= m_tokens.size()) throw std::runtime_error("unexpected end of BVH"); return m_tokens[m_cursor]; }
    void Expect(const std::string& value) const { if (Lower(Peek()) != Lower(value)) throw std::runtime_error("expected " + value); ++m_cursor; }
    std::size_t ParseSize() const { const std::string value = Peek(); ++m_cursor; std::size_t parsed = 0U; try { parsed = static_cast<std::size_t>(std::stoul(value)); } catch (...) { throw std::runtime_error("invalid integer"); } return parsed; }
    float ParseFloat() const {
        const std::string value = Peek();
        ++m_cursor;
        try {
            const float parsed = std::stof(value);
            if (!std::isfinite(parsed)) throw std::runtime_error("non-finite float");
            return parsed;
        } catch (const std::runtime_error&) {
            throw;
        } catch (...) {
            throw std::runtime_error("invalid float");
        }
    }
    void ParseRoot(BvhSkeleton& skeleton, int parent) const { Expect("ROOT"); ParseJoint(skeleton, parent); }
    void ParseJoint(BvhSkeleton& skeleton, int parent) const {
        BvhNode node;
        node.name = Peek();
        ++m_cursor;
        Expect("{");
        Expect("OFFSET");
        node.offset = Vec3{ParseFloat(), ParseFloat(), ParseFloat()};
        Expect("CHANNELS");
        const std::size_t channelCount = ParseSize();
        if (channelCount > 9U) throw std::runtime_error("too many BVH channels");
        for (std::size_t channel = 0U; channel < channelCount; ++channel) {
            const std::string channelName = Peek();
            ++m_cursor;
            const std::string lowered = Lower(channelName);
            if (lowered != "xposition" && lowered != "yposition" && lowered != "zposition" &&
                lowered != "xrotation" && lowered != "yrotation" && lowered != "zrotation") {
                throw std::runtime_error("unsupported BVH channel");
            }
            node.channels.push_back(channelName);
        }
        const int index = static_cast<int>(skeleton.nodes.size());
        node.parent = parent;
        skeleton.nodes.push_back(node);
        skeleton.restLocalRotations.push_back(Quat::Identity());
        while (m_cursor < m_tokens.size() && (Lower(Peek()) == "joint" || Lower(Peek()) == "end")) {
            if (Lower(Peek()) == "joint") { Expect("JOINT"); ParseJoint(skeleton, index); }
            else ParseEndSite();
        }
        Expect("}");
    }
    void ParseEndSite() const { Expect("End"); Expect("Site"); Expect("{"); Expect("OFFSET"); (void)ParseFloat(); (void)ParseFloat(); (void)ParseFloat(); Expect("}"); }
};

// CMU BVH is conventionally Y-up.  Rx(+90 degrees) maps it to GTA's
// right-handed Z-up frame: (x,y,z) -> (x,-z,y).  Units are deliberately an
// argument: CMU files are commonly centimetres (0.01 m), while other BVH
// producers use metres or inches (0.0254 m).
inline Vec3 BvhYUpToGta(const Vec3& value, float sourceUnitsToMeters) {
    const float scale = std::isfinite(sourceUnitsToMeters) && sourceUnitsToMeters > 0.0f ? sourceUnitsToMeters : 1.0f;
    return Vec3{value.x * scale, -value.z * scale, value.y * scale};
}
inline Quat BvhRotationYUpToGta(const Quat& value) {
    const Quat conversion = saik::FromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, kPi * 0.5f);
    return saik::Normalize(conversion * saik::Normalize(value) * saik::Conjugate(conversion));
}
inline Clip BvhToClip(const BvhClip& bvh, const std::string& name = "bvh", float sourceUnitsToMeters = 0.01f) {
    Clip clip;
    clip.name = name;
    clip.fps = bvh.frameTime > kEpsilon ? 1.0f / bvh.frameTime : 60.0f;
    clip.frames.reserve(bvh.frames.size());
    for (const BvhFrame& source : bvh.frames) {
        ClipFrame frame;
        frame.localRotations.reserve(source.localRotations.size());
        for (const Quat& rotation : source.localRotations) frame.localRotations.push_back(BvhRotationYUpToGta(rotation));
        frame.rootTranslation = BvhYUpToGta(source.rootTranslation, sourceUnitsToMeters);
        frame.localTranslations.reserve(bvh.skeleton.nodes.size());
        for (const BvhNode& node : bvh.skeleton.nodes) frame.localTranslations.push_back(BvhYUpToGta(node.offset, sourceUnitsToMeters));
        clip.frames.push_back(std::move(frame));
    }
    return clip;
}

// Name map plus rest-pose local alignment. The map intentionally has no baked Rockstar data.
struct RetargetEntry { int sourceBone = -1; int targetBone = -1; Quat alignment = Quat::Identity(); };
struct RetargetMap { std::vector<RetargetEntry> entries; };
inline std::string CanonicalBoneName(std::string value) {
    std::string result;
    for (char character : value) {
        if (std::isalnum(static_cast<unsigned char>(character)) != 0) result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
    }
    if (result.size() > 5U && result.compare(0U, 5U, "right") == 0) result.erase(0U, 5U);
    if (result.size() > 4U && result.compare(0U, 4U, "left") == 0) result.erase(0U, 4U);
    return result;
}
inline RetargetMap BuildRetargetMap(const BvhSkeleton& source, const Skeleton& target) {
    RetargetMap result; for (std::size_t sourceIndex = 0U; sourceIndex < source.nodes.size(); ++sourceIndex) { for (std::size_t targetIndex = 0U; targetIndex < target.names.size(); ++targetIndex) { if (CanonicalBoneName(source.nodes[sourceIndex].name) == CanonicalBoneName(target.names[targetIndex])) { RetargetEntry entry; entry.sourceBone = static_cast<int>(sourceIndex); entry.targetBone = static_cast<int>(targetIndex); entry.alignment = Quat::Identity(); if (!target.restLocalRotations.empty() && source.restLocalRotations.size() == source.nodes.size()) { const Quat targetRest = target.restLocalRotations[targetIndex]; const Quat sourceRest = source.restLocalRotations[sourceIndex]; entry.alignment = targetRest * saik::Conjugate(sourceRest); } result.entries.push_back(entry); break; } } } return result;
}
inline Pose RetargetPose(const RetargetMap& map, const BvhFrame& sourcePose, const Skeleton& target) {
    Pose result; result.localRotations.assign(target.names.size(), Quat::Identity()); result.localTranslations = target.restLocalTranslations; for (const RetargetEntry& entry : map.entries) { if (entry.sourceBone < 0 || entry.targetBone < 0 || static_cast<std::size_t>(entry.sourceBone) >= sourcePose.localRotations.size() || static_cast<std::size_t>(entry.targetBone) >= result.localRotations.size()) continue; result.localRotations[static_cast<std::size_t>(entry.targetBone)] = saik::Normalize(entry.alignment * sourcePose.localRotations[static_cast<std::size_t>(entry.sourceBone)]); } result.rootTranslation = sourcePose.rootTranslation; return result;
}

} // namespace samm
