#include "samm/samm.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>
using namespace samm;
int main() {
    Clip clip; clip.tags = MotionTag::Run; clip.frames.resize(54000U);
    for (std::size_t index = 0U; index < clip.frames.size(); ++index) {
        const float phase = static_cast<float>(index) * 0.006f; ClipFrame& frame = clip.frames[index]; frame.hasFeature = true;
        frame.feature.leftFootPosition = Vec3{std::sin(phase), std::cos(phase), 0.0f}; frame.feature.rightFootPosition = Vec3{-std::sin(phase), std::cos(phase), 0.0f};
        frame.feature.leftFootVelocity = Vec3{std::cos(phase), -std::sin(phase), 0.0f}; frame.feature.rightFootVelocity = Vec3{-std::cos(phase), std::sin(phase), 0.0f}; frame.feature.hipVelocity = Vec3{std::cos(phase), std::sin(phase), 0.0f};
        for (std::size_t point = 0U; point < kTrajectorySamples; ++point) { frame.feature.futurePositions[point] = Vec3{std::sin(phase + static_cast<float>(point)), std::cos(phase + static_cast<float>(point)), 0.0f}; frame.feature.futureFacing[point] = Vec3{std::cos(phase), std::sin(phase), 0.0f}; }
    }
    Database database; database.Build({clip}); std::vector<SearchQuery> queries(100U); for (std::size_t queryIndex = 0U; queryIndex < queries.size(); ++queryIndex) queries[queryIndex].feature = database.frames[(queryIndex * 997U) % database.frames.size()].feature;
    auto measure = [&](bool accelerated) { volatile std::size_t sink = 0U; const auto start = std::chrono::steady_clock::now(); for (const SearchQuery& query : queries) sink += accelerated ? database.Search(query).frame : database.BruteForce(query).frame; const auto stop = std::chrono::steady_clock::now(); (void)sink; return std::chrono::duration<double, std::micro>(stop - start).count() / static_cast<double>(queries.size()); };
    std::cout << "brute_us_per_search=" << measure(false) << " accelerated_us_per_search=" << measure(true) << "\n";
}
